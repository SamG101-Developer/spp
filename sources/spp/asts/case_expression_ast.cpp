module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.case_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.case_utils;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.pattern_solver;
import spp.analyse.utils.type_join;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.boolean_literal_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_destructure_ast;
import spp.asts.case_pattern_variant_else_ast;
import spp.asts.case_pattern_variant_expression_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.is_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.logical_expression_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_deref_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_case;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::analyse::utils::pattern_solver, MatchPlan);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::asts::meta, SubjectOnMatch);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CaseExpressionAst::CaseExpressionAst(
  decltype(TokCase) &&tok_case,
  decltype(Cond) &&cond,
  decltype(TokOf) &&tok_of,
  decltype(Branches) &&branches) :
  TokCase(std::move(tok_case)),
  Cond(std::move(cond)),
  TokOf(std::move(tok_of)),
  Branches(std::move(branches)) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokCase, SppTokenType::KW_CASE, "case", this->Cond ? this->Cond->PosStart() : 0);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokOf, SppTokenType::KW_OF, "of", this->Cond ? this->Cond->PosEnd() : 0);
}

spp::asts::CaseExpressionAst::~CaseExpressionAst() = default;

auto spp::asts::CaseExpressionAst::NewNonPatternMatch(
  decltype(TokCase) &&tok_case, decltype(Cond) &&cond, Unique<InnerScopeExpressionAst> &&first,
  decltype(Branches) &&branches) -> Unique<CaseExpressionAst> {
  // A condition that is one "is" ("case x is P { .. }") is the
  // pattern matching "case x of { is P { .. } }", so the pattern
  // is matched against the subject directly, and its coverage
  // seen, rather than through a boolean.
  if (const auto is_expr = cond->To<IsExpressionAst>()) {
    auto is_patterns = Vec<Unique<CasePatternVariantAst>>();
    is_patterns.emplace_back(std::move(is_expr->Rhs));
    branches.insert(
      branches.begin(),
      MakeUnique<CaseExpressionBranchAst>(
        std::move(is_expr->TokOp), std::move(is_patterns), nullptr, std::move(first)));
    return MakeUnique<CaseExpressionAst>(
      std::move(tok_case), std::move(is_expr->Lhs), nullptr, std::move(branches));
  }

  // Convert consecutive if/else-if/else branches into case
  // pattern matching.
  auto patterns = Vec<Unique<CasePatternVariantAst>>(1);
  patterns[0] = MakeUnique<CasePatternVariantExpressionAst>(
    BooleanLiteralAst::FromCppVal(true, tok_case->PosStart()));
  auto first_branch = MakeUnique<CaseExpressionBranchAst>(
    nullptr, std::move(patterns), nullptr, std::move(first));
  branches.insert(branches.begin(), std::move(first_branch));

  // Return the final, newly created, case expression AST.
  auto out = MakeUnique<CaseExpressionAst>(
    std::move(tok_case), std::move(cond), nullptr, std::move(branches));
  return out;
}

auto spp::asts::CaseExpressionAst::_FallsThrough() const -> bool {
  // Before Stage 7 has worked out what the branches cover, only an
  // "else" says nothing falls through.
  if (Branches.empty()) { return true; }
  if (_Plan != nullptr) { return _Plan->Coverage.FallsThrough; }
  return not analyse::utils::pattern_solver::IsElseBranch(*Branches.back());
}

auto spp::asts::CaseExpressionAst::PosStart() const -> std::size_t {
  // Use the "case" token.
  return TokCase->PosStart();
}

auto spp::asts::CaseExpressionAst::PosEnd() const -> std::size_t {
  // Use the "of" token, or condition.
  return TokOf != nullptr ? TokOf->PosEnd() : (_WrittenCond != nullptr ? _WrittenCond : Cond)->PosEnd();
}

auto spp::asts::CaseExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<CaseExpressionAst>(
    AstClone(TokCase),
    AstClone(Cond),
    AstClone(TokOf),
    AstCloneVec(Branches));
  c->LoweredFromIsExpr = LoweredFromIsExpr;
  c->LoweredFromTryOperator = LoweredFromTryOperator;
  c->ValueDiscarded = ValueDiscarded;
  c->_KeepsTemporaryOnFallThrough = _KeepsTemporaryOnFallThrough;
  c->_Drops = _Drops;
  c->_WrittenCond = AstClone(_WrittenCond);
  c->_SubjectLet = AstClone(_SubjectLet);
  return c;
}

auto spp::asts::CaseExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokCase).append(" ");
  SPP_STRING_APPEND((_WrittenCond != nullptr ? _WrittenCond : Cond)).append(" ");
  SPP_STRING_APPEND(TokOf).append(TokOf ? " {\n" : "");
  SPP_STRING_EXTEND(Branches, "\n");
  SPP_STRING_APPEND_RAW(TokOf ? "\n}" : "");
  SPP_STRING_END;
}

auto spp::asts::CaseExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create the scope for the case expression.
  using namespace spp::analyse::errors;
  using namespace spp::analyse::utils;
  auto scope_name = ScopeBlockName::FromParts(
    "case-expr", {}, PosStart());
  _AgreedType = nullptr;
  _AgreedRef = nullptr;
  sm.CreateAndMoveIntoNewScope(std::move(scope_name), Nullopt);
  Ast::Stage2_GenTopLvlScopes(sm, meta);
  _HoistSubject(sm, meta);

  // The condition is never what the "case" is assigned to, so it
  // does not see that target: a lowered "is" as the condition has
  // "Bool" branches of its own to agree on. A deref ("case *x of")
  // may look like a move.
  {
    const auto _meta_guard = MetaGuard(meta);
    if (IsDeref(*Cond)) { meta.AllowMoveDeref = true; }
    meta.ClearAssignmentTarget();
    Cond->Stage7_AnalyseSemantics(sm, meta);
  }

  // Analyse the condition expression.
  common_errors::RequirePrimary(*Cond, sm);

  // The subject as the branches' tests read it, so that they
  // never evaluate the condition again.
  _SubjectType = Cond->InferType(sm, meta);
  const auto subject = TypeRef::Of(*_SubjectType, *sm.CurrentScope);
  _SubjectValue = pattern_solver::DeclareSubjectValue(subject, Cond->PosStart(), sm);

  // Without "of", the condition is tested directly, so it has to be
  // a boolean.
  const auto tests_condition_directly = not Branches.empty() and Branches[0]->TestsConditionDirectly();

  RaiseIf<SppExpressionNotBooleanError>(
    tests_condition_directly and not LoweredFromIsExpr
    and not type_predicates::IsTypeBool(subject, *sm.CurrentScope),
    ERR_ARGS(*Cond, *_SubjectType, "case"));

  // What a condition tested directly binds where it is true holds in
  // the branch taken then: the first.
  if (tests_condition_directly) { Branches[0]->Body->SetBoundOnEntry(expr_utils::BoundWhenTrue(*Cond)); }

  // Analyse each branch. Each drops its bindings at its end,
  // except in a lowered "is", which hands them on to the statement
  // it is in. Nothing takes a branch's value when nothing takes
  // the "case"'s.
  for (auto const &branch : Branches) {
    branch->SetDropsBindings(not LoweredFromIsExpr);
    if (ValueDiscarded) { expr_utils::MarkValueDiscarded(*branch->Body); }

    // Check the "else" branch is the last branch (also checks
    // there is only 1 "else" branch).
    RaiseIf<SppCaseBranchElseNotLastError>(
      branch->Patterns[0]->To<CasePatternVariantElseAst>() and branch != Branches.back(),
      ERR_ARGS(*branch, *Branches.back()));

    // Analyse the branch.
    {
      const auto _meta_guard = MetaGuard(meta);
      meta.CaseCondition = Cond.get();
      branch->Stage7_AnalyseSemantics(sm, meta);
    }
  }

  // Enforce consistent branch type return values; either the
  // values are being propagated up to an identifier, or they
  // should all be void. A discarded "case" has no value to agree
  // on: a branch's value is reported as discarded, where it is.
  if (not ValueDiscarded) {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = Cond.get();
    meta.IgnoreMissingElseBranchForInference = true;
    const auto join = case_utils::JoinBranches(Branches, sm, meta);
    const auto agreed = join.Solve();

    // A function named as a branch's value stands for the
    // overload the case's type asks for.
    join.InstantiateFnValues(agreed, sm, meta);
    _AgreedType = agreed.Type;
    _AgreedRef = agreed.Type != nullptr ? MakeShared<TypeRef>(TypeRef::Of(*agreed.Type, *sm.CurrentScope)) : nullptr;
  }

  // What the branches match, worked out fresh for each analysis.
  // A branch that can never match (after an "else", after every
  // value is matched) is an error: it has no use. One the
  // compiler wrote itself (the "else" of a lowered "is") is not
  // the author's to remove.
  _Plan = nullptr;
  auto const &coverage = Plan(sm, meta).Coverage;
  for (auto const &[i, branch] : Branches | genex::views::enumerate) {
    if (coverage.Reachable[i] or branch->PosStart() == 0) { continue; }
    Raise<SppCaseBranchUnreachableError>(ERR_ARGS(*branch, *Branches[coverage.ShadowedBy[i].value_or(i)]));
  }

  // Move out of the case expression scope.
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::CaseExpressionAst::_HoistSubject(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // A copy analysed again starts from the subject as written.
  if (_WrittenCond != nullptr) { Cond = std::move(_WrittenCond); }
  _SubjectLet = nullptr;

  // A destructuring pattern reads the subject through a clone of it
  // ("CasePatternVariantDestructureAst::_AnalyseDestructure"). A clone
  // of an analysed expression is analysed and checked again: a call's
  // arguments twice, its closures' scopes opened by one walk and not
  // the other. A place clones as a name. A deref is read as a name
  // when its operand is one, so a deref of anything else hoists the
  // operand and keeps the deref over the name ("$case@").
  const auto clones_subject = genex::any_of(Branches, [](Unique<CaseExpressionBranchAst> const &branch) {
    return genex::any_of(branch->Patterns, [](Unique<CasePatternVariantAst> const &pattern) {
      return pattern->To<CasePatternVariantDestructureAst>() != nullptr;
    });
  });
  if (not clones_subject) { return; }

  auto *const deref = IsDeref(*Cond) ? Cond->To<PostfixExpressionAst>() : nullptr;
  auto hoisted = expr_utils::HoistOnce(deref != nullptr ? *deref->Lhs : *Cond, "$case", sm, meta, false);
  if (hoisted.Let == nullptr) { return; }
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    hoisted.Let->Stage7_AnalyseSemantics(sm, meta);
  }
  _SubjectLet = std::move(hoisted.Let);
  if (deref != nullptr) {
    _WrittenCond = AstClone(Cond);
    deref->Lhs = AstClone(hoisted.Name);
    return;
  }
  _WrittenCond = std::move(Cond);
  Cond = AstClone(hoisted.Name);
}

auto spp::asts::CaseExpressionAst::Plan(
  ScopeManager &sm, CompilerMetaData &meta) -> MatchPlan const& {
  // Use the cached plan that has already been computed, if it
  // exists.
  IMPORT_UTILS;
  if (_Plan != nullptr) { return *_Plan; }

  // The subject type is the condition's type, as it was before
  // any branch narrowed it. This isn't always boolean, for
  // example if we are doing a pattern matching operation: array,
  // tuple, class etc.
  const auto subject_type = _SubjectType != nullptr
    ? _SubjectType
    : Cond->InferType(sm, meta);

  const auto subject = TypeRef::Of(*subject_type, *sm.CurrentScope);

  // Solve the patterns once, against the subject's type, and
  // hand each branch its part of the plan.
  _Plan = MakeShared<pattern_solver::MatchPlan>(pattern_solver::Solve(Branches, subject, _SubjectValue, sm, meta));
  for (auto const &[i, branch] : Branches | genex::views::enumerate) {
    branch->UsePlan(*_Plan, i);
  }
  return *_Plan;
}

auto spp::asts::CaseExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Move into the "case" scope and check the memory status
  // of the symbols in the branches.
  sm.MoveToNextScope();

  // Check the memory state of the condition. Tested directly, its
  // true edge is the first branch.
  const auto condition = drop_utils::TemporaryRegion(*sm.CurrentScope);
  if (_SubjectLet != nullptr) {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    _SubjectLet->Stage8_CheckMemory(sm, meta);
  }
  if (not Branches.empty() and Branches[0]->TestsConditionDirectly()) { LogicalExpressionAst::MarkCondition(*Cond); }
  Cond->Stage8_CheckMemory(sm, meta);
  // A subject a branch takes stays in the frame: the branch's
  // bindings read it, and what it holds loans of stays locked.
  // Matching it moves nothing (a branch that takes it is checked
  // as it takes it), so a "cmp" subject is not a move of one.
  mem_utils::ValidateSymbolMemory(
    *Cond, *Cond, sm, meta,
    {.CheckMove = false, .CheckMoveFromBorrowedCtx = false, .MarkMoves = false,
     .Dest = mem_utils::MoveDest::kStaysInFrame});

  // The subject, when it is a value this "case" can take
  // one it owns (not a borrow, which is someone else's to
  // give away) and that is not "Copy" (copying leaves the
  // original in place).
  auto const &plan = Plan(sm, meta);
  const auto cond_sym = plan.SubjectHeld.IsMoveOnly()
    ? sm.CurrentScope->FindVarSymbolOutermost(*Cond).first
    : nullptr;

  const auto subject = cond_sym != nullptr and not cond_sym->IsBorrow() ? cond_sym : nullptr;

  auto const &branches = Branches;
  auto const &coverage = plan.Coverage;
  // A temporary the "case" is over ("case mk() of") is held by
  // nothing once a path out of it does not take it: a branch that
  // keeps it drops it at its end (or where it is left early), and
  // so does falling through every branch.
  const auto temporary = subject == nullptr and drop_utils::IsTemporary(*Cond, sm, meta);
  for (auto const &[i, branch] : branches | genex::views::enumerate) {
    branch->SetKeepsTemporary(temporary and coverage.Reachable[i] and plan.Edges.OnMatch[i] == SubjectOnMatch::kKeep);
  }
  _KeepsTemporaryOnFallThrough = temporary and coverage.FallsThrough;

  // Validate the memory state across all branches (also calls
  // stage 8 from within).
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = Cond.get();
    meta.CaseSubject = subject;
    // An "is" never takes its subject on a match: its bindings are
    // views of it, which the subject's owner keeps owning.
    _Drops.FallThrough = case_utils::ValidateInconsistentMemory(
      *this, branches, coverage, FromPtr(subject != nullptr and not LoweredFromIsExpr ? &plan.Edges : nullptr),
      condition.Declared(), LogicalExpressionAst::HeldWhenTrue(*Cond), sm, meta);
  }

  // Move out of the case expression scope.
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::CaseExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;
  // Scope shift.
  sm.MoveToNextScope();
  if (_SubjectLet != nullptr) {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    meta.LlvmAssignmentTarget = nullptr;
    _SubjectLet->Stage11_CodeGen(sm, meta, ctx);
  }

  // Determine if this "case" will be yielding an expression,
  // and generate the condition. The expression flag is needed
  // when considering PHI node handling.

  // The condition first: an "is" in it declares the names it binds (and the subject it narrows), which the branches
  // read, and so does inferring what this "case" yields.
  const auto llvm_cond = [&] {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    meta.LlvmAssignmentTarget = nullptr;
    return Cond->Stage11_CodeGen(sm, meta, ctx);
  }();

  // The subject as the branches' tests read it. A temporary one the
  // branches or the fall-through may keep needs a slot to drop it from.
  auto subject_ptr = static_cast<llvm::Value*>(nullptr);
  if (auto const &plan = Plan(sm, meta); plan.ReadsSubject) {
    subject_ptr = codegen::BindSubjectValue(plan, llvm_cond, ctx);
  }
  const auto keeps_temporary = _KeepsTemporaryOnFallThrough or genex::any_of(
    Branches, [](auto const &branch) { return branch->KeepsTemporary(); });
  if (keeps_temporary and subject_ptr == nullptr and llvm_cond != nullptr) {
    subject_ptr = codegen::LlvmEntrySpill(llvm_cond, "case.temporary", ctx);
  }
  const auto subject_ref = keeps_temporary
    ? MakeShared<TypeRef>(Plan(sm, meta).SubjectHeld.WithoutConvention())
    : nullptr;

  // A "case" yields a value when something is catching it, or
  // when it is the desugaring of an "is", which is a boolean
  // expression wherever it appears, including the condition
  // positions that assign nothing, or being passed straight to
  // a call ("f(case b { x } else { y })")
  const auto falls_through = Plan(sm, meta).Coverage.FallsThrough;
  // A "case" written as a statement ("ValueDiscarded") yields nothing: its branches' values are dropped where each
  // ends, and need not agree on a type.
  const auto yields_value = not falls_through and not LoweredFromIsExpr and not ValueDiscarded and [&] {
    const auto _meta_guard = MetaGuard(meta);
    meta.IgnoreMissingElseBranchForInference = true;

    // A target type with no target is one an enclosing loop or
    // "case" left for its own values ("exit x", a branch's final
    // expression), not one this "case" is being assigned to. It
    // would be checked against this case's branches as if it were.
    if (meta.AssignmentTarget == nullptr) { meta.AssignmentTargetType = nullptr; }
    return not codegen::IsValuelessType(
      codegen::GetLlvmTypeOf(InferTypeRef(sm, meta), ctx));
  }();

  const auto is_expr = meta.AssignmentTarget != nullptr
    or LoweredFromIsExpr
    or LoweredFromTryOperator
    or yields_value;

  // Create the end basic block. The branches start in the block
  // the condition ended in, with no block between: a branch hint
  // ("std::hints::likely") is lost unless its "llvm.expect" is in
  // the same block as the branch it feeds, as LLVM removes every
  // "expect" in a block once it has seen that block's own branch.
  const auto case_entry_bb = ctx.Builder.GetInsertBlock();
  const auto func = case_entry_bb->getParent();
  const auto case_end_bb = llvm::BasicBlock::Create(
    *ctx.Context, "case.end", func);

  auto phi = static_cast<llvm::PHINode*>(nullptr);
  auto ret_ref = Shared<TypeRef>(nullptr);
  if (is_expr) {
    // The phi merges the value yielded by each branch, so it
    // belongs in the end block (where every branch body branches
    // to at the end of the branch's body), not the entry block.
    ctx.Builder.SetInsertPoint(case_end_bb);

    // Create a PHI handler with "n" reserved values, 1 for each
    // branch that might get entered for this "case" expression.
    const auto n = static_cast<unsigned>(Branches.size());

    // An "is" desugars into branches yielding "true" and "false",
    // so the merged value is a boolean by construction. Inferring
    // it instead would re-walk the branches with the scope
    // manager standing where codegen left it rather than where
    // analysis did, and a disagreement there surfaces as a type
    // mismatch raised from the middle of code generation.
    // "ret_ref" stays null with it, which is what stops the
    // branches trying to widen a bool into a variant on the way
    // into the phi.
    const auto llvm_phi_ty = [&] {
      if (LoweredFromIsExpr) { return static_cast<llvm::Type*>(llvm::Type::getInt1Ty(*ctx.Context)); }
      ret_ref = MakeShared<TypeRef>(InferTypeRef(sm, meta));
      return codegen::GetLlvmTypeOf(*ret_ref, ctx);
    }();

    if (not codegen::IsValuelessType(llvm_phi_ty)) {
      phi = ctx.Builder.CreatePHI(
        llvm_phi_ty, n, "case.phi");
    }
  }

  // Set "case" information to the meta struct for branches and
  // patterns to use.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = Cond.get();
    meta.LlvmCaseCondition = llvm_cond;
    meta.LlvmEndBB = case_end_bb;
    meta.LlvmPhi = phi;

    // Branches need the yielded type, not just the phi's llvm type,
    // so they can wrap a member value into a variant.
    meta.LlvmCaseResultType = ret_ref;

    // Generate each branch (no return value because branches don't
    // return generated ir, rather the PHI nodes get registered as
    // ret values, and the body code is generated by branching (auto
    // bound).
    ctx.Builder.SetInsertPoint(case_entry_bb);
    meta.LlvmCaseTemporary = keeps_temporary ? subject_ptr : nullptr;
    meta.LlvmCaseTemporaryType = subject_ref;
    for (auto const &branch : Branches) {
      branch->Stage11_CodeGen(sm, meta, ctx);
    }

    // After the last branch, the insert point is the fall-through
    // block reached when no pattern matched (the end block), so it
    // needs a terminator. Semantic analysis guarantees that for expr
    // assignments, one branch will be taken (every value is matched),
    // and a "case" matching every value never reaches it either.
    if (not ctx.Builder.GetInsertBlock()->hasTerminator()) {
      if (is_expr or not falls_through) { ctx.Builder.CreateUnreachable(); }
      else {
        if (_KeepsTemporaryOnFallThrough and subject_ptr != nullptr) {
          codegen::EmitDrop(*subject_ref, subject_ptr, sm, meta, ctx);
        }
        codegen::EmitOuterDrops(_Drops.FallThrough, *this, sm, meta, ctx);
        ctx.Builder.CreateBr(case_end_bb);
      }
    }

    // Clean up by setting the new insertion point as the end of the
    // case block (for new code to generate at following this "case"
    // expr), and exit the scope.
  }
  ctx.Builder.SetInsertPoint(case_end_bb);
  sm.MoveOutOfCurrentScope();
  return phi;
}

auto spp::asts::CaseExpressionAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Scopes.
  sm.MoveToNextScope();
  if (_SubjectLet != nullptr) { _SubjectLet->EvaluateCompTime(sm, meta); }

  // Load meta information for compile-time resolution.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = Cond.get();

    // The subject's comptime value, for the tests to read.
    IMPORT_UTILS;
    auto const &plan = Plan(sm, meta);
    if (plan.ReadsSubject) {
      Cond->EvaluateCompTime(sm, meta);
      if (meta.CompTimeResult != nullptr) { case_utils::BindSubjectCompTimeValue(plan, *meta.CompTimeResult); }
    }

    // Delegate to the branches' compile-time resolution (break
    // at first match).
    meta.CompTimeResult = nullptr;
    for (auto const &branch : Branches) {
      branch->EvaluateCompTime(sm, meta);
      if (meta.CompTimeResult != nullptr) { break; }
    }

    // Otherwise, if no branches matched, this is non-returning,
    // so nullptr is fine.
  }
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::CaseExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  IMPORT_UTILS;
  using generate::common_types_precompiled::VoidAt;

  // Ensure consistency across branches. Also done in "Stage7_AnalyseSemantics", which is what covers a case in
  // statement position - nothing asks one of those for its type, so this would never run for it.
  //
  // Todo: the other half of the rule is not enforced. Branches must agree with each other, and where the case is not
  //  used as an expression that agreed type should be "Void" - "case x of { == 1 { 1 } else { 2 } }" discards an
  //  "S32" that nothing asked for. A case carries no signal for which of the two positions it is in, which is what
  //  the missing half needs; see the red test in "test_ast_case_expression.cpp".
  const auto agreed_type = _AgreedType != nullptr
    ? _AgreedType
    : case_utils::JoinBranches(Branches, sm, meta).Solve().Type;

  // A "case" that can fall through every branch has no value on that path, so it needs an "else" to be one: either
  // written, or every value matched by the branches ("pattern_solver::Solve").
  const auto falls_through = _FallsThrough();
  RaiseIf<SppCaseBranchMissingElseError>(
    falls_through and not meta.IgnoreMissingElseBranchForInference,
    ERR_ARGS(*this, *Branches.back()));

  // A "case" with no "else" can finish without running any branch at all, so whatever its branches are, it is not
  // "Never": the fall-through path is reachable, and the value it produces on that path is no value. Handing back the
  // branches' type here instead is what made "case a { case b { abort() } }" crash - the inner case reads as "Never",
  // so the outer branch believes its body cannot complete and terminates the block the inner case falls through to
  // with "unreachable", which is exactly the path taken whenever "b" is false.
  //
  // @n
  // This is also half of the Todo above: a case that is not an expression yields nothing, and falling through is the
  // one case of that which can be told apart here, because covering every value is mandatory in expression position.
  if (falls_through) { return VoidAt(PosStart()); }

  // Nothing falls through, and every branch that can match diverges: no path leaves the "case" at all, so it is "!",
  // whatever its "ret" branches' own types. An "else { unreachable() }" used to supply the "!" this needs.
  if (_Plan != nullptr and Diverges(sm, meta)) {
    return generate::common_types_precompiled::NeverAt(PosStart());
  }

  // Return the branches' agreed type. If there are any
  // branches, otherwise Void.
  return agreed_type == nullptr
    ? VoidAt(PosStart())
    : agreed_type;
}

auto spp::asts::CaseExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The type "InferType" settles on where it is asked ("Void" when the "case" falls through, "!" when no path leaves
  // it); when that is the branches' agreed type, it is the one resolved at stage 7.
  const auto type = InferType(sm, meta);
  if (_AgreedRef != nullptr and type == _AgreedType) { return *_AgreedRef; }
  return type != nullptr ? TypeRef::Of(*type, *sm.CurrentScope) : TypeRef();
}

auto spp::asts::CaseExpressionAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  IMPORT_UTILS;
  // Before Stage 7 has worked out what it covers, only an
  // "else" says nothing falls through, and every branch counts.
  // Not cached: what a branch's body does can depend on where it is asked from - a "gen" diverges once a "GenOnce"
  // is lowered to a subroutine for code generation ("GenExpressionAst::Diverges"), not while it is analysed.
  auto diverges = not _FallsThrough();
  for (auto i = 0uz; diverges and i < Branches.size(); ++i) {
    diverges = (_Plan != nullptr and not _Plan->Coverage.Reachable[i]) or Branches[i]->Body->Diverges(sm, meta);
  }
  return diverges;
}

SPP_MOD_END
