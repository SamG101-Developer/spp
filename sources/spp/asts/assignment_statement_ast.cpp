module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.assignment_statement_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.borrows;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.object_initializer_ast;
import spp.asts.parenthesised_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_drop;
import spp.lex.tokens;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// What a target reaches its place through, where that is a value
  /// worked out rather than a name: "v[mut i]" in "v[mut i]@" and in
  /// "v[mut i].a.b", "f(x)" in "f(x).a". None for "a", "a.b" or "a@".
  static auto ComputedRoot(ExpressionAst &target) -> Opt<ExpressionAst&>;
}

auto spp::asts::ComputedRoot(ExpressionAst &target) -> Opt<ExpressionAst&> {
  auto *root = &target;
  while (true) {
    if (auto *const paren = root->To<ParenthesisedExpressionAst>(); paren != nullptr) { root = paren->Expr.get(); }
    else if (IsRuntimeMemberAccess(*root) or IsDeref(*root)) { root = root->To<PostfixExpressionAst>()->Lhs.get(); }
    else { break; }
  }
  const auto named = root->To<IdentifierAst>() != nullptr or IsStaticMemberAccess(*root);
  return root == &target or named ? Nullopt : Opt<ExpressionAst&>(*root);
}

SPP_MOD_BEGIN
/// [CHECKED]
spp::asts::AssignmentStatementAst::AssignmentStatementAst(
  decltype(Lhs) &&lhs,
  decltype(TokAssign) &&tok_assign,
  decltype(Rhs) &&rhs) :
  Lhs(std::move(lhs)),
  TokAssign(std::move(tok_assign)),
  Rhs(std::move(rhs)) {
  // Default the assignment token.
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokAssign, SppTokenType::TK_ASSIGN, "=");
}

/// [CHECKED]
spp::asts::AssignmentStatementAst::~AssignmentStatementAst() = default;

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::PosStart() const -> std::size_t {
  // Use the leftmost assignment target.
  return Lhs.front()->PosStart();
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::PosEnd() const -> std::size_t {
  // Use the rightmost assignment value.
  return Rhs.back()->PosEnd();
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<AssignmentStatementAst>(
    AstCloneVec(Lhs),
    AstClone(TokAssign),
    AstCloneVec(Rhs));
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Lhs, ", ");
  SPP_STRING_APPEND_RAW(" ");
  SPP_STRING_APPEND(TokAssign);
  SPP_STRING_APPEND_RAW(" ");
  SPP_STRING_EXTEND(Rhs, ", ");
  SPP_STRING_END;
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Each target takes one value: the parser reads both sides as independent
  // lists, so their counts are only checked here.
  RaiseIf<SppAssignmentCountMismatchError>(
    Lhs.size() != Rhs.size(),
    ERR_ARGS(*Lhs.front(), Lhs.size(), *Rhs.front(), Rhs.size()));

  // For each part of the left-hand-side, ensure it is semantically valid. Use
  // the deref helper to allow a "move-looking" ast on the left side.
  for (auto const &lhs_expr : Lhs) {
    const auto _meta_guard = MetaGuard(meta);
    meta.AllowMoveDeref = asts::IsDeref(*lhs_expr);
    lhs_expr->Stage7_AnalyseSemantics(sm, meta);

    // A "case" subject in a branch that narrowed it is a view of one member of
    // its variant: writing all of it may change the member the branch reads it
    // as. A field written through it keeps the member.
    auto const *const id = lhs_expr->To<IdentifierAst>();
    auto const *const sym = id != nullptr ? sm.CurrentScope->FindVarSymbol(FromPtr(id)) : nullptr;
    if (sym != nullptr and regions::IsView(*sym) and not sym->ViewSteps.empty()) {
      const auto root_ref = sym->ViewRoot->TypeRefIn(*sm.CurrentScope);
      RaiseIf<SppNarrowedSubjectAssignedError>(
        type_members::VariantMemberAt(root_ref, sym->ViewSteps.back(), *sm.CurrentScope).has_value(),
        ERR_ARGS(*sym->ViewRoot->Name, *lhs_expr));
    }
  }

  // For each part of the right-hand-side, ensure it is semantically valid. Use
  // the return type overload helper to assist with selecting return type
  // overload functions.
  for (auto i = 0uz; i < Rhs.size(); ++i) {
    const auto _meta_guard = MetaGuard(meta);
    if (asts::IsFuncCall(*Rhs[i])) {
      meta.ReturnTypeOverloadResolverType = MakeShared<TypeRef>(Lhs[i]->InferTypeRef(sm, meta));
    }

    // Bind the left-hand-side information to the meta context, then analyse the
    // right-hand-side expression.
    _BindTarget(i, sm, meta);
    Rhs[i]->Stage7_AnalyseSemantics(sm, meta);
  }

  // Check each target may be written, and that its value's type fits it.
  for (auto i = 0uz; i < Lhs.size(); ++i) {
    _CheckTargetWritable(i, sm, meta);

    // Ensure the lhs and rhs have the same type. Use the "assignable" general
    // type comparison function. The types written out only for the error.
    const auto lhs_ref = Lhs[i]->InferTypeRef(sm, meta);
    const auto rhs_ref = Rhs[i]->InferTypeRef(sm, meta);
    if (not type_compare::Assignable(lhs_ref, rhs_ref, *sm.CurrentScope, *sm.CurrentScope)) {
      const auto lhs_type = Lhs[i]->InferType(sm, meta);
      const auto rhs_type = Rhs[i]->InferType(sm, meta);
      Raise<SppTypeMismatchError>(
        ERR_ARGS(*Lhs[i], *lhs_type, *Rhs[i], *rhs_type));
    }

    // A function named as the value stands for the overload the target's type
    // asks for.
    fn_values::InstantiateFnValue(rhs_ref, lhs_ref, sm, meta);
  }
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Because we support "a, b = b, a", every right-hand-side value is verified
  // before any left-hand-side target is.
  const auto _build = analyse::utils::memory_state::ValueBuild(*sm.CurrentScope);
  for (auto i = 0uz; i < Rhs.size(); ++i) { _CheckValueMemory(i, sm, meta); }

  // A value worked out to reach a place ("v[mut f(x)]@", "f(x).a") is used as
  // it is anywhere else: it moves and borrows what it is given. Only the write
  // is through it, so nothing it borrows is held by the target. Every place is
  // reached before any is written, as generated.
  for (auto const &target : Lhs) {
    const auto root = ComputedRoot(*target);
    if (not root.has_value()) { continue; }
    const auto _meta_guard = MetaGuard(meta);
    meta.AssignmentTarget = nullptr;
    root->Stage8_CheckMemory(sm, meta);
  }

  auto drops = analyse::utils::body_facts::AssignmentDrops();
  for (auto i = 0uz; i < Lhs.size(); ++i) { drops.Overwrite.emplace_back(_CheckTargetMemory(i, sm, meta)); }
  meta.Facts->Assignments.Set(*this, std::move(drops));
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::_BindTarget(
  const std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void {
  // Set the assignment target and its type onto the meta context, allowing the
  // asts to look back into what target it's being set into.
  meta.AssignmentTarget = AstCloneShared(Lhs[i]->To<IdentifierAst>());
  meta.AssignmentTargetType = Lhs[i]->InferType(sm, meta);

  // A borrow binding given a borrow through a "GenOnce" frame ("a = v[mut i]")
  // keeps the frame as long as itself.
  auto const *const target = analyse::utils::mem_utils::AssignmentTargetSymbol(*sm.CurrentScope, meta);
  meta.FrameHome = target != nullptr and target->IsBorrow() ? target->ScopeDefinedIn : nullptr;
}

auto spp::asts::AssignmentStatementAst::_CheckTargetWritable(
  const std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void {
  IMPORT_UTILS;
  auto const &lhs_expr = *Lhs[i];

  // Attribute assignment (ie "x.y = z") requires an outermost "mut" symbol, or
  // one borrowed other than immutably.
  if (regions::IsAttr(lhs_expr, sm)) {
    auto const &lhs_sym = *sm.CurrentScope->FindVarSymbolOutermost(lhs_expr).first;
    auto const &state = memory_state::StateOf(*sm.CurrentScope, lhs_sym);
    RaiseIf<SppInvalidMutationError>(
      not(lhs_sym.MemInfo->AstBorrowed or lhs_sym.IsMutable),
      ERR_ARGS(*lhs_sym.Name, *TokAssign, *state.AstInitialization, "immutable outer sym"));
    RaiseIf<SppInvalidMutationError>(
      lhs_sym.TypeRefIn(*sm.CurrentScope).Conv == ConventionTag::REF,
      ERR_ARGS(*lhs_sym.Name, *TokAssign, *state.AstInitialization, "immutable borrow"));
  }

  // One through a value worked out ("v[i].a = z") must not reach it by an
  // immutable borrow.
  if (const auto root = ComputedRoot(*Lhs[i]); root.has_value()) {
    common_errors::RequireNotRefBorrow(root->InferTypeRef(sm, meta), lhs_expr, *TokAssign);
  }

  // Dereference assignment (ie "x@ = y") writes through a borrow, so the borrow
  // being dereferenced must be mutable.
  if (IsDeref(lhs_expr)) {
    const auto borrow_ref = lhs_expr.To<PostfixExpressionAst>()->Lhs->InferTypeRef(sm, meta);
    RaiseIf<SppInvalidMutationError>(
      borrow_ref.IsBorrowed() and borrow_ref.Conv != ConventionTag::MUT,
      ERR_ARGS(lhs_expr, *TokAssign, lhs_expr, "immutable borrow"));
  }
}

auto spp::asts::AssignmentStatementAst::_CheckValueMemory(
  const std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void {
  IMPORT_UTILS;
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto &rhs_expr = *Rhs[i];

  // The variable, when the whole of one is the target (Stage 7 has found it).
  auto *const target_sym = Lhs[i]->To<IdentifierAst>() != nullptr
    ? sm.CurrentScope->FindVarSymbolOutermost(*Lhs[i]).first : nullptr;

  // Partially validate the memory of the right-hand-side expression, if it is
  // an attribute being set.
  mem_utils::ValidateSymbolMemory(
    rhs_expr, *TokAssign, sm, meta,
    {.CheckMove = regions::IsAttr(*Lhs[i], sm), .CheckPartialMove = false, .MarkMoves = false});

  // A replacement value ends every loan the old one held, a yield's included
  // (and the loans it reached through its generator).
  if (target_sym != nullptr) { memory_state::ReleaseLoans(loans, *target_sym); }

  // Next run the standard memory analysis on the rhs expression, providing it
  // with the assignment info from this AST.
  {
    const auto _meta_guard = MetaGuard(meta);
    _BindTarget(i, sm, meta);
    meta.AssignmentTargetSymbol = target_sym;
    rhs_expr.Stage8_CheckMemory(sm, meta);
  }

  // For a left-hand-side identifier (symbolic), activate any loans (escaping
  // borrows) on it, before fully validating the memory of the right-hand-side
  // expression, marking the move.
  if (target_sym != nullptr) { memory_state::ActivateLoans(loans, *target_sym); }
  mem_utils::MoveIntoBuild(
    rhs_expr, *TokAssign, sm, meta,
    {.Dest = mem_utils::MoveDest::kStaysInFrame});
}

auto spp::asts::AssignmentStatementAst::_CheckTargetMemory(
  const std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const
  -> Opt<analyse::utils::drop_utils::OwnedValue> {
  IMPORT_UTILS;
  auto old = Opt<drop_utils::OwnedValue>();
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto &lhs_expr = *Lhs[i];
  auto *const lhs_sym = sm.CurrentScope->FindVarSymbolOutermost(lhs_expr).first;
  const auto is_id = lhs_expr.To<IdentifierAst>() != nullptr;
  const auto is_attr = regions::IsAttr(lhs_expr, sm);

  // Writing over a value that a live coroutine, future or iterator borrows
  // changes what that borrow points at, just as moving it out would, and is
  // refused the same way.
  if (is_attr or is_id) {
    borrows::ConflictWithLoansOn(loans, *lhs_sym, lhs_expr, sm);
  }

  // For an attribute-based left-hand-side, we ensure that the object is valid
  // and mark it as being written in place. Resolve the partial move. What the
  // part still holds is dropped before it is written over.
  if (is_attr) {
    mem_utils::ValidateSymbolMemory(
      lhs_expr, *TokAssign, sm, meta,
      {.CheckMoveFromBorrowedCtx = false, .MarkMoves = false, .IsPlaceWritten = true});
    old = drop_utils::OwnedBeforeWrite(FromPtr(lhs_sym), lhs_expr, sm, meta);

    // Writing something that is no place (a temporary's attribute) puts nothing
    // back.
    if (const auto written = regions::PlaceOf(lhs_expr, *sm.CurrentScope, meta)) {
      memory_state::StateOf(*sm.CurrentScope, *lhs_sym).RemovePartialMoves(*written);
    }
  }

  // Writing through a borrow ("x@ = ..", "v[mut i].a = ..") writes over
  // whatever it points at, and uses the borrow.
  else if (IsDeref(lhs_expr) or ComputedRoot(lhs_expr).has_value()) {
    if (const auto borrow = lhs_expr.To<PostfixExpressionAst>()->Lhs->To<IdentifierAst>()) {
      if (const auto borrow_sym = sm.CurrentScope->FindVarSymbol(FromPtr(borrow))) {
        borrows::RaiseIfConflictedUse(*borrow_sym, *sm.CurrentScope);
      }
    }
    old = drop_utils::OwnedBeforeWrite(Nullopt, lhs_expr, sm, meta);
  }

  // Otherwise, resolve the moved identifier's memory status to the
  // "initialised" state.
  else if (is_id) {
    // An immutable may be given its value once: only if no path here has given
    // it one yet. A value held now, on some path only, or since moved on, was a
    // first one (a loop body's second time round included).
    auto &state = memory_state::StateOf(*sm.CurrentScope, *lhs_sym);
    const auto never_given = not state.Given
      and state.AstInitialization == nullptr
      and not state.MaybeInit;

    RaiseIf<SppInvalidMutationError>(
      not lhs_sym->IsMutable and not never_given,
      ERR_ARGS(
        *lhs_sym->Name, *TokAssign,
        *(state.AstInitialization != nullptr ? state.AstInitialization : state.AstMoved), "immutable sym"));

    old = drop_utils::OwnedOnPath(*lhs_sym, state, *sm.CurrentScope, *this, sm, meta);
    state.InitializedBy(*this);

    // A holder moved in whole ("x = c", "x = (c, 1)") hands its loans to the
    // name it is moved into.
    for (auto const *from : mem_utils::HoldersMovedIn(*Rhs[i], *sm.CurrentScope)) {
      if (from != lhs_sym) { memory_state::TransferLoans(loans, *from, *lhs_sym); }
    }
  }

  // What the value borrows has to outlive what now holds it.
  if (lhs_sym != nullptr) {
    const auto rhs_outermost = sm.CurrentScope->FindVarSymbolOutermost(*Rhs[i]).first;
    borrows::EnforceBorrowsOutliveHolder(*lhs_sym, FromPtr(rhs_outermost), *this, sm);
  }
  return old;
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  // What Stage 8 found each target still holds.
  auto const &drops = meta.Facts->Assignments.Of(*this);

  // Use a 2-pass system to ensure that "a, b = b, a" is supported and doesn't
  // clobber the values being reused. Firstly generate all the right-hand-side
  // values into llvm ir.
  auto llvm_rhs_vals = Vec<llvm::Value*>{};
  llvm_rhs_vals.reserve(Rhs.size());
  auto held = codegen::HeldParts(ctx);
  for (auto i = 0uz; i < Rhs.size(); ++i) {
    const auto _meta_guard = MetaGuard(meta);
    _BindTarget(i, sm, meta);

    // Built straight into the target's slot only when it is the one target:
    // with more, a later value may still read that target. Optimization.
    auto const *const id = Lhs[i]->To<IdentifierAst>();
    if (Lhs.size() == 1 and id != nullptr and not drops.Overwrite[i].has_value()) {
      meta.LlvmAssignmentTarget = sm.CurrentScope->FindVarSymbol(FromPtr(id))->LlvmInfo->Alloca;
    }

    auto value = held.Hold(*Rhs[i], Rhs[i]->Stage11_CodeGen(sm, meta, ctx), meta);

    // Standard slot coercions for variants/function-values. Todo: Can we skip
    // the "if" check here?
    const auto target_ref = Lhs[i]->InferTypeRef(sm, meta);
    if (target_ref.Symbol != nullptr) {
      value = codegen::CoerceToSlot(
        value, target_ref, Rhs[i]->InferTypeRef(sm, meta), sm, "assign.variant", ctx);
    }
    llvm_rhs_vals.emplace_back(value);
  }

  // Resolve every LHS store location, still before any stores happen. This
  // finalises the expression swapping support.
  // Each is its place's address: "a = v" a variable's storage (loading it would
  // yield the value), "x.y = v" the field's, "x@ = v" what the borrow points at.
  auto llvm_lhs_locs = Vec<llvm::Value*>{};
  llvm_lhs_locs.reserve(Lhs.size());
  for (auto i = 0uz; i < Lhs.size(); ++i) {
    llvm_lhs_locs.emplace_back(codegen::LlvmPlaceAddr(*Lhs[i], sm, meta, ctx));
  }

  held.Release();

  // Now that every value and location has been computed off the
  // (pre-assignment) state, commit the stores.
  for (auto i = 0uz; i < Lhs.size(); ++i) {
    // A "Void" value has no storage to write, and nothing to write to it.
    if (llvm_lhs_locs[i] == nullptr and llvm_rhs_vals[i] == nullptr) { continue; }
    SPP_ASSERT(llvm_lhs_locs[i] != nullptr and llvm_rhs_vals[i] != nullptr);

    // Emit a drop if we are overwriting a value that needs the drop (value,
    // field or under a borrow).
    if (auto const &old = drops.Overwrite[i]; old.has_value()) {
      codegen::EmitDrop(
        Lhs[i]->InferTypeRef(sm, meta).WithoutConvention(), llvm_lhs_locs[i],
        sm, meta, ctx, old->Moved, old->TakenApart);
    }
    ctx.Builder.CreateStore(llvm_rhs_vals[i], llvm_lhs_locs[i]);

    // A binding that a move left empty holds a value again: a debugger needs to
    // show it.
    if (const auto id = Lhs[i]->To<IdentifierAst>(); id != nullptr) {
      codegen::ResumeVariable(ctx, *sm.CurrentScope->FindVarSymbol(FromPtr(id))->LlvmInfo);
    }
  }

  // Statements are always generated into a builder so no need to return
  // anything.
  return nullptr;
}

/// [CHECKED]
auto spp::asts::AssignmentStatementAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Evaluate every value before any is stored, as codegen does, so that
  // "a, b = b, a" reads the values from before the assignment.
  auto values = Vec<Unique<ExpressionAst>>{};
  values.reserve(Rhs.size());
  for (auto const &rhs_expr : Rhs) {
    rhs_expr->EvaluateCompTime(sm, meta);
    values.emplace_back(std::move(meta.CompTimeResult));
  }

  // Move each value into its target's symbol.
  for (auto i = 0uz; i < Lhs.size(); ++i) {
    const auto lhs_sym = sm.CurrentScope->FindVarSymbolOutermost(*Lhs[i]).first;

    // Assign to a full identifier.
    if (Lhs[i]->To<IdentifierAst>() != nullptr) {
      lhs_sym->CompTimeValue = std::move(values[i]);
    }

    // Assign to an attribute.
    else if (regions::IsAttr(*Lhs[i], sm)) {
      comp_time_intrinsics::SetCompTimeAttrValue(
        *lhs_sym->OwnCompTimeValue()->To<ObjectInitializerAst>(),
        *Lhs[i], std::move(values[i]), sm);
    }

    // Otherwise, unsupported in the comptime context.
    else {
      Raise<SppInvalidCompTimeOperationError>(ERR_ARGS(*Lhs[i]));
    }
  }
}

SPP_MOD_END
