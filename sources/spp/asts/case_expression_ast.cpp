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
import spp.analyse.utils.body_facts;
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

auto spp::asts::CaseExpressionAst::PosStart() const -> std::size_t {
  // Use the "case" token.
  return TokCase->PosStart();
}

auto spp::asts::CaseExpressionAst::PosEnd() const -> std::size_t {
  // Use the "of" token, or condition.
  return TokOf != nullptr ? TokOf->PosEnd() : Cond->PosEnd();
}

auto spp::asts::CaseExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<CaseExpressionAst>(
    AstClone(TokCase),
    AstClone(Cond),
    AstClone(TokOf),
    AstCloneVec(Branches));
  c->ValueDiscarded = ValueDiscarded;
  c->_Subject = AstClone(_Subject);
  c->_SubjectLet = AstClone(_SubjectLet);
  return c;
}

auto spp::asts::CaseExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokCase).append(" ");
  SPP_STRING_APPEND(Cond).append(" ");
  SPP_STRING_APPEND(TokOf).append(TokOf ? " {\n" : "");
  SPP_STRING_EXTEND(Branches, "\n");
  SPP_STRING_APPEND_RAW(TokOf ? "\n}" : "");
  SPP_STRING_END;
}

auto spp::asts::CaseExpressionAst::IsFromIsExpr(
  CompilerMetaData const &meta) const -> bool {
  const auto from = meta.Facts->SourceOf(*this);
  return from.has_value() and from->To<IsExpressionAst>() != nullptr;
}

auto spp::asts::CaseExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create the scope for the case expression.
  using namespace spp::analyse::errors;
  using namespace spp::analyse::utils;
  auto scope_name = ScopeBlockName::FromParts(
    "case-expr", {}, PosStart());
  auto &resolved = meta.Facts->Matches.Set(*this, {});
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);
  _HoistSubject(sm, meta);

  // The condition is never what the "case" is assigned to, so it
  // does not see that target: a lowered "is" as the condition has
  // "Bool" branches of its own to agree on. A deref ("case *x of")
  // may look like a move.
  {
    const auto _meta_guard = MetaGuard(meta);
    if (IsDeref(*_Subject)) { meta.AllowMoveDeref = true; }
    meta.ClearAssignmentTarget();
    _Subject->Stage7_AnalyseSemantics(sm, meta);
  }

  // Analyse the condition expression.
  common_errors::RequirePrimary(*_Subject, sm);

  // The subject as the branches' tests read it, so that they
  // never evaluate the condition again.
  const auto subject_type = _Subject->InferType(sm, meta);
  const auto subject = TypeRef::Of(*subject_type, *sm.CurrentScope);
  auto subject_value = pattern_solver::DeclareSubjectValue(subject, _Subject->PosStart(), sm);

  // Without "of", the condition is tested directly, so it has to be
  // a boolean.
  const auto tests_condition_directly = not Branches.empty() and Branches[0]->TestsConditionDirectly();

  RaiseIf<SppExpressionNotBooleanError>(
    tests_condition_directly and not IsFromIsExpr(meta)
    and not type_predicates::IsTypeBool(subject, *sm.CurrentScope),
    ERR_ARGS(*Cond, *subject_type, "case"));

  // What a condition tested directly binds where it is true holds in
  // the branch taken then: the first.
  if (tests_condition_directly) { Branches[0]->Body->SetBoundOnEntry(expr_utils::BoundWhenTrue(*_Subject, meta)); }

  // Analyse each branch. Each drops its bindings at its end,
  // except in a lowered "is", which hands them on to the statement
  // it is in. Nothing takes a branch's value when nothing takes
  // the "case"'s.
  for (auto const &branch : Branches) {
    if (ValueDiscarded) { expr_utils::MarkValueDiscarded(*branch->Body); }

    // Check the "else" branch is the last branch (also checks
    // there is only 1 "else" branch).
    RaiseIf<SppCaseBranchElseNotLastError>(
      branch->Patterns[0]->To<CasePatternVariantElseAst>() and branch != Branches.back(),
      ERR_ARGS(*branch, *Branches.back()));

    // Analyse the branch.
    {
      const auto _meta_guard = MetaGuard(meta);
      meta.CaseCondition = _Subject.get();
      branch->Stage7_AnalyseSemantics(sm, meta);
    }
  }

  // Enforce consistent branch type return values; either the
  // values are being propagated up to an identifier, or they
  // should all be void. A discarded "case" has no value to agree
  // on: a branch's value is reported as discarded, where it is.
  if (not ValueDiscarded) {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = _Subject.get();
    const auto join = case_utils::JoinBranches(Branches, sm, meta);
    resolved.Agreed = join.Solve();

    // A function named as a branch's value stands for the
    // overload the case's type asks for.
    join.InstantiateFnValues(resolved.Agreed, sm, meta);
  }

  // What the branches match, solved once against the subject's type
  // as it was before any branch narrowed it.
  // A branch that can never match (after an "else", after every
  // value is matched) is an error: it has no use. One the
  // compiler wrote itself (the "else" of a lowered "is") is not
  // the author's to remove.
  resolved.Plan = MakeShared<MatchPlan>(
    pattern_solver::Solve(Branches, subject, std::move(subject_value), sm, meta));
  auto const &coverage = resolved.Plan->Coverage;
  for (auto const &[i, branch] : Branches | genex::views::enumerate) {
    if (coverage.Reachable[i] or branch->PosStart() == 0) { continue; }
    Raise<SppCaseBranchUnreachableError>(ERR_ARGS(*branch, *Branches[coverage.ShadowedBy[i].value_or(i)]));
  }

  // A "case" that can fall through every branch has no value on
  // that path, so one whose branches give a value that is used
  // needs an "else", or branches matching every value.
  RaiseIf<SppCaseBranchMissingElseError>(
    coverage.FallsThrough and not ValueDiscarded and resolved.Agreed.GivesValue(*sm.CurrentScope),
    ERR_ARGS(*this, *Branches.back()));
}

auto spp::asts::CaseExpressionAst::_HoistSubject(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Hoisted before, it is hoisted again from what was written.
  if (_Subject == nullptr or _SubjectLet != nullptr) { _Subject = AstClone(Cond); }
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

  auto &value = IsDeref(*_Subject) ? _Subject->To<PostfixExpressionAst>()->Lhs : _Subject;
  auto hoisted = expr_utils::HoistOnce(*value, "$case", sm, meta, false);
  if (hoisted.Let == nullptr) { return; }
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    hoisted.Let->Stage7_AnalyseSemantics(sm, meta);
  }
  _SubjectLet = std::move(hoisted.Let);
  value = AstClone(hoisted.Name);
}

auto spp::asts::CaseExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  const auto _scope_guard = sm.Enter(*this);

  // Check the memory state of the condition. Tested directly, its
  // true edge is the first branch.
  const auto condition = drop_utils::TemporaryRegion(*sm.CurrentScope);
  if (_SubjectLet != nullptr) {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    _SubjectLet->Stage8_CheckMemory(sm, meta);
  }
  if (not Branches.empty() and Branches[0]->TestsConditionDirectly()) {
    LogicalExpressionAst::MarkCondition(*_Subject, meta);
  }
  _Subject->Stage8_CheckMemory(sm, meta);
  // A subject a branch takes stays in the frame: the branch's
  // bindings read it, and what it holds loans of stays locked.
  // Matching it moves nothing (a branch that takes it is checked
  // as it takes it), so a "cmp" subject is not a move of one.
  mem_utils::ValidateSymbolMemory(
    *_Subject, *_Subject, sm, meta,
    {.CheckMove = false, .CheckMoveFromBorrowedCtx = false, .MarkMoves = false,
     .Dest = mem_utils::MoveDest::kStaysInFrame});

  // The subject, when it is a value this "case" can take
  // one it owns (not a borrow, which is someone else's to
  // give away) and that is not "Copy" (copying leaves the
  // original in place).
  auto const &plan = *meta.Facts->Matches.Of(*this).Plan;
  const auto cond_sym = plan.SubjectHeld.IsMoveOnly()
    ? sm.CurrentScope->FindVarSymbolOutermost(*_Subject).first
    : nullptr;

  const auto subject = cond_sym != nullptr and not cond_sym->IsBorrow() ? cond_sym : nullptr;

  auto const &branches = Branches;
  auto const &coverage = plan.Coverage;
  const auto temporary = subject == nullptr and drop_utils::IsTemporary(*_Subject, sm, meta);
  auto drops = body_facts::CaseDrops{.KeepsTemporary = temporary and coverage.FallsThrough};

  // Validate the memory state across all branches (also calls
  // stage 8 from within).
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = _Subject.get();
    meta.CaseSubject = subject;
    // An "is" never takes its subject on a match: its bindings are
    // views of it, which the subject's owner keeps owning.
    drops.FallThrough = case_utils::ValidateInconsistentMemory(
      *this, coverage, FromPtr(subject != nullptr and not IsFromIsExpr(meta) ? &plan.Edges : nullptr),
      condition.Declared(), LogicalExpressionAst::HeldWhenTrue(*_Subject, meta), sm, meta);
  }

  // A temporary the "case" is over ("case mk() of") is held by
  // nothing once a path out of it does not take it: a branch that
  // keeps it drops it at its end (or where it is left early), and
  // so does falling through every branch.
  for (auto const &[i, branch] : branches | genex::views::enumerate) {
    meta.Facts->Branches.Edit(*branch).KeepsTemporary =
      temporary and coverage.Reachable[i] and plan.Edges.OnMatch[i] == SubjectOnMatch::kKeep;
  }
  meta.Facts->Cases.Set(*this, std::move(drops));
}

auto spp::asts::CaseExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;
  const auto _scope_guard = sm.Enter(*this);
  if (_SubjectLet != nullptr) {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    meta.LlvmAssignmentTarget = nullptr;
    _SubjectLet->Stage11_CodeGen(sm, meta, ctx);
  }

  // The condition first: an "is" in it declares the names it binds (and the subject it narrows), which the branches
  // read.
  const auto llvm_cond = [&] {
    const auto _meta_guard = MetaGuard(meta);
    meta.ClearAssignmentTarget();
    meta.LlvmAssignmentTarget = nullptr;
    return _Subject->Stage11_CodeGen(sm, meta, ctx);
  }();

  // The subject as the branches' tests read it. A temporary one the
  // branches or the fall-through may keep needs a slot to drop it from.
  auto const &plan = *meta.Facts->Matches.Of(*this).Plan;
  auto *subject_ptr = plan.ReadsSubject ? codegen::BindSubjectValue(plan, llvm_cond, ctx) : nullptr;
  auto const &drops = meta.Facts->Cases.Of(*this);
  const auto keeps_temporary = drops.KeepsTemporary or genex::any_of(
    Branches, [&](auto const &branch) { return meta.Facts->Branches.Of(*branch).KeepsTemporary; });
  if (keeps_temporary and subject_ptr == nullptr and llvm_cond != nullptr) {
    subject_ptr = codegen::LlvmEntrySpill(llvm_cond, "case.temporary", ctx);
  }
  const auto subject_ref = keeps_temporary
    ? MakeShared<TypeRef>(plan.SubjectHeld.WithoutConvention())
    : nullptr;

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
  if (not ValueDiscarded) {
    // The phi merges the value yielded by each branch, so it
    // belongs in the end block (where every branch body branches
    // to at the end of the branch's body), not the entry block.
    ctx.Builder.SetInsertPoint(case_end_bb);

    // Create a PHI handler with "n" reserved values, 1 for each
    // branch that might get entered for this "case" expression.
    const auto n = static_cast<unsigned>(Branches.size());

    ret_ref = MakeShared<TypeRef>(InferTypeRef(sm, meta));
    const auto llvm_phi_ty = codegen::GetLlvmTypeOf(*ret_ref, ctx);
    if (not codegen::IsValuelessType(llvm_phi_ty)) {
      phi = ctx.Builder.CreatePHI(
        llvm_phi_ty, n, "case.phi");
    }
  }

  // Set "case" information to the meta struct for branches and
  // patterns to use.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = _Subject.get();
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
    for (auto const &[i, branch] : Branches | genex::views::enumerate) {
      branch->CodeGen(plan, plan.Branches[i], sm, meta, ctx);
    }

    // After the last branch, the insert point is the fall-through
    // block reached when no pattern matched (the end block), so it
    // needs a terminator. A "case" matching every value never
    // reaches it.
    if (not ctx.Builder.GetInsertBlock()->hasTerminator()) {
      if (not plan.Coverage.FallsThrough) { ctx.Builder.CreateUnreachable(); }
      else {
        if (drops.KeepsTemporary and subject_ptr != nullptr) {
          codegen::EmitDrop(*subject_ref, subject_ptr, sm, meta, ctx);
        }
        codegen::EmitOuterDrops(drops.FallThrough, *this, sm, meta, ctx);

        // Used, one that falls through is "Void" (stage 7).
        if (phi != nullptr) { phi->addIncoming(codegen::VoidStructValue(ctx), ctx.Builder.GetInsertBlock()); }
        ctx.Builder.CreateBr(case_end_bb);
      }
    }
  }

  // New code following this "case" is generated in its end block.
  ctx.Builder.SetInsertPoint(case_end_bb);
  return phi;
}

auto spp::asts::CaseExpressionAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  const auto _scope_guard = sm.Enter(*this);
  if (_SubjectLet != nullptr) { _SubjectLet->EvaluateCompTime(sm, meta); }

  // Load meta information for compile-time resolution.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.CaseCondition = _Subject.get();

    // The subject's comptime value, for the tests to read.
    IMPORT_UTILS;
    auto const &plan = *meta.Facts->Matches.Of(*this).Plan;
    if (plan.ReadsSubject) {
      _Subject->EvaluateCompTime(sm, meta);
      if (meta.CompTimeResult != nullptr) { case_utils::BindSubjectCompTimeValue(plan, *meta.CompTimeResult); }
    }

    // Delegate to the branches' compile-time resolution (break
    // at first match).
    meta.CompTimeResult = nullptr;
    for (auto const &[i, branch] : Branches | genex::views::enumerate) {
      branch->EvaluateMatch(plan, plan.Branches[i], sm, meta);
      if (meta.CompTimeResult != nullptr) { break; }
    }

    // Otherwise, if no branches matched, this is non-returning,
    // so nullptr is fine.
  }
}

auto spp::asts::CaseExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  IMPORT_UTILS;
  using generate::common_types_precompiled::VoidAt;

  // No path leaves the "case": nothing falls through, and every
  // branch that can match diverges, whatever its own type.
  if (Diverges(sm, meta)) { return generate::common_types_precompiled::NeverAt(PosStart()); }

  // Otherwise what its branches agreed on at stage 7: nothing, for
  // one whose value is discarded. One that can fall through has no
  // value either, whatever its branches do.
  auto const &resolved = meta.Facts->Matches.Of(*this);
  return resolved.Plan->Coverage.FallsThrough or resolved.Agreed.Type == nullptr
    ? VoidAt(PosStart())
    : resolved.Agreed.Type;
}

auto spp::asts::CaseExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The type "InferType" settles on where it is asked ("Void" when the "case" falls through, "!" when no path leaves
  // it); when that is the branches' agreed type, it is the one resolved at stage 7.
  const auto type = InferType(sm, meta);
  const auto resolved = meta.Facts->Matches.Find(*this);
  if (type != nullptr and resolved.has_value() and type == resolved->Agreed.Type) { return *resolved->Agreed.Ref; }
  return type != nullptr ? TypeRef::Of(*type, *sm.CurrentScope) : TypeRef();
}

auto spp::asts::CaseExpressionAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  IMPORT_UTILS;
  // Not cached: what a branch's body does can depend on where it is asked from - a "gen" diverges once a "GenOnce"
  // is lowered to a subroutine for code generation ("GenExpressionAst::Diverges"), not while it is analysed.
  auto const &coverage = meta.Facts->Matches.Of(*this).Plan->Coverage;
  if (coverage.FallsThrough) { return false; }
  auto tm = sm.NewManagerIn(*this);
  for (auto const &[i, branch] : Branches | genex::views::enumerate) {
    if (coverage.Reachable[i] and not branch->Diverges(tm, meta)) { return false; }
  }
  return true;
}

SPP_MOD_END
