module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.marker_sups;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.aliases;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::marker_sups {
  /**
   * The type itself, then each class it is superimposed as, that is a marker: "Gen", "Try" and the like are
   * superimposed as often as they are the type written. The type itself is judged as it is held (a borrow is no
   * marker), its super classes as the classes they are.
   * @param ref The type, as it is held.
   * @param scope The scope the type and its super classes are read in.
   * @param is_marker Whether a type is the marker being searched for.
   * @return Every match, the type itself first.
   */
  static auto FindMarkerSups(
    TypeRef const &ref,
    Scope const &scope,
    FuncRef<bool(TypeRef const &)> is_marker)
    -> Vec<TypeRef>;

  /**
   * Whether a member reached through a forward needs the forwarded-to value borrowed mutably: a method every
   * overload of which takes "&mut self" ("index_mut", reached by "v[mut i]"). A field, or a method with any other
   * overload, is reached through an immutable borrow.
   * @param member The member reached through the forward, or @c nullptr when the forward is not a member access.
   * @param target The type "FwdMut" forwards to.
   * @param sm The scope manager, for the overload lookup.
   * @param meta The compiler meta data, for the overload lookup.
   * @return Whether the member needs "fwd_mut".
   */
  static auto MemberNeedsMut(
    Opt<IdentifierAst const&> member,
    TypeRef const &target,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> bool;
}

auto spp::analyse::utils::marker_sups::FindMarkerSups(
  TypeRef const &ref,
  Scope const &scope,
  FuncRef<bool(TypeRef const &)> is_marker)
  -> Vec<TypeRef> {
  auto found = Vec<TypeRef>();
  if (is_marker(ref)) { found.emplace_back(ref); }
  for (auto const &sup : type_members::SuperClsRefs(ref, scope)) {
    if (is_marker(sup)) { found.emplace_back(sup); }
  }
  return found;
}

auto spp::analyse::utils::marker_sups::MemberNeedsMut(
  Opt<IdentifierAst const&> member,
  TypeRef const &target,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> bool {
  if (not member.has_value() or target.Symbol == nullptr or target.Symbol->LinkedScope == nullptr) { return false; }
  auto any_self = false;
  for (auto const &overload : overload_resolution::GetAllFnScopes(*member, FromPtr(target.Symbol->LinkedScope), sm, meta)) {
    auto const *const self_param = overload.Proto->FnParamGroup->GetSelfParam();
    if (self_param == nullptr) { continue; }
    if (self_param->Conv == nullptr or *self_param->Conv != ConventionTag::MUT) { return false; }
    any_self = true;
  }
  return any_self;
}

auto spp::analyse::utils::marker_sups::IsCopyMarker(
  TypeRef const &kind, Scope const &scope) -> bool {
  return kind.IsA(*asts::generate::common_types_precompiled::COPY, scope);
}

auto spp::analyse::utils::marker_sups::IsDropMarker(
  TypeRef const &kind, Scope const &scope) -> bool {
  return kind.IsA(*asts::generate::common_types_precompiled::DROP, scope);
}

auto spp::analyse::utils::marker_sups::IsFwdMarker(
  TypeRef const &kind, Scope const &scope) -> bool {
  using asts::generate::common_types_precompiled::FWD_MUT;
  using asts::generate::common_types_precompiled::FWD_REF;
  return kind.IsA(*FWD_REF, scope) or kind.IsA(*FWD_MUT, scope);
}

auto spp::analyse::utils::marker_sups::FindFnSup(
  TypeAst const &type, Scope const &scope) -> TypeRef {
  //
  const auto type_sym = scope.FindTypeSymbol(type);

  // Callable quick-fix to use the constrained callable type
  // rather than the genuine one for memory-analysis reasons;
  // constraint of FunMov but passed as FunMut needs to still
  // use the FunMov overload.
  for (auto const &constraint : type_sym->TypeConstraints) {
    if (type_predicates::IsTypeFunction(TypeRef::ForKindCheck(*constraint, scope), scope)) {
      return TypeRef::Of(*constraint, scope);
    }
  }

  // Check the type itself and all its supertypes (a type
  // superimposing a function type is also callable). Either is
  // looked at through an alias ("ForKindCheck" and "Of" both
  // follow one): an alias of a function type is callable as its
  // target.
  // The convention is how the callable is held, not what it is:
  // a "&FunRef" is a "FunRef", not the "FunMut" it extends.
  const auto bare = type.WithoutConvention();
  if (not bare->IsCompilerGeneratedType()
    and type_predicates::IsTypeFunction(TypeRef::ForKindCheck(*bare, scope), scope)) {
    return TypeRef::Of(*bare, scope);
  }
  for (auto const &sup : type_members::SuperClsRefs(TypeRef::ForKindCheck(*type_sym, scope), scope)) {
    if (type_predicates::IsTypeFunction(sup, scope)) { return sup; }
  }

  return TypeRef();
}

auto spp::analyse::utils::marker_sups::HoldsNoValueOfItsArgs(
  TypeSymbol &sym, Scope const &scope) -> bool {
  // The type itself, then everything it superimposes: a user's
  // class extending "GenOnce" is a generator just as "GenOnce" is.
  const auto names_only = [&scope](TypeRef const &ref) {
    return type_predicates::IsTypeGenerator(ref, scope)
      or type_predicates::IsTypeFunction(ref, scope);
  };

  // Asked for nearly every written type with arguments, so a class's answer is
  // kept on it. A generic parameter's sups are its constraints, read where it
  // is asked, so it is worked out each time.
  if (sym.HoldsNoValueOfArgs.has_value()) { return *sym.HoldsNoValueOfArgs; }
  const auto ref = TypeRef::ForKindCheck(sym, scope);
  const auto holds_none = names_only(ref)
    or genex::any_of(type_members::SuperClsRefs(ref, scope), names_only);
  if (not sym.IsGn()) { sym.HoldsNoValueOfArgs = holds_none; }
  return holds_none;
}

auto spp::analyse::utils::marker_sups::FindGenSup(
  TypeRef const &ref, Scope const &scope,
  ExpressionAst const &expr, FuncRef<Shared<TypeAst>()> spell,
  StrView what, const bool raise) -> TypeRef {
  //
  using errors::SppExpressionNotGeneratorError;
  using errors::SppExpressionAmbiguousGeneratorError;

  // A generic type is deliberately *not* rejected here: a parameter constrained to "Gen[T]" is a generator, its
  // "LinkedScope" carries the constraint's super types, and "Iterator::concat" relies on that. The sibling guards in
  // "FindTrySup" and "FindFwdSups" bail out on generics instead, which is the inconsistency their shared Todo is
  // about - so only the lookup itself is guarded.
  // Todo: Like Copy, can we rely on constraints here? Add
  //  unit tests. Reconcile with the "IsGn()" early-outs in "FindTrySup"/"FindFwdSups" at the same time.
  const auto type_sym = ref.Symbol;
  if (type_sym == nullptr) {
    if (raise) {
      const auto type = spell();
      Raise<SppExpressionNotGeneratorError>(ERR_ARGS(expr, *type, what));
    }
    return TypeRef();
  }

  // Search the type itself, then its super classes by symbol,
  // for a direct generator type. A borrow of one is a generator
  // too ("g.res()" on a "&mut Gen[S32]"): whether it may be
  // resumed is the "send" call's "&mut self" to check, so the
  // kind checks, which match no borrow, are given the type itself.
  const auto generator_candidates = FindMarkerSups(
    ref.WithoutConvention(), scope,
    [&](TypeRef const &t) { return type_predicates::IsTypeGenerator(t, scope); });

  // If there are no Gen or GenOnce super types, then the
  // generator and yield type cannot be obtained, so either
  // throw an error or return nullptr.
  if (generator_candidates.empty()) {
    if (raise) {
      const auto type = spell();
      Raise<SppExpressionNotGeneratorError>(ERR_ARGS(expr, *type, what));
    }
    return TypeRef();
  }

  // If there are more than 1 Gen or GenOnce super types, then
  // the generator and yield types would be ambiguous, so either
  // throw an error or return nullptr.
  if (generator_candidates.size() > 1) {
    if (raise) {
      const auto type = spell();
      Raise<SppExpressionAmbiguousGeneratorError>(ERR_ARGS(expr, *type, what));
    }
    return TypeRef();
  }

  return generator_candidates[0];
}

auto spp::analyse::utils::marker_sups::GenSupOf(
  TypeRef const &ref, Scope const &scope) -> TypeRef {
  if (ref.Symbol == nullptr) { return TypeRef(); }
  const auto candidates = FindMarkerSups(
    ref.WithoutConvention(), scope,
    [&](TypeRef const &t) { return type_predicates::IsTypeGenerator(t, scope); });
  return candidates.size() == 1 ? candidates[0] : TypeRef();
}

auto spp::analyse::utils::marker_sups::GenYieldOf(
  TypeRef const &gen)
  -> TypeRef {
  if (gen.Symbol == nullptr) { return TypeRef(); }
  return gen.Symbol->TypeArgRef("Yield");
}

auto spp::analyse::utils::marker_sups::GenSendOf(
  TypeRef const &gen,
  Scope const &scope)
  -> TypeRef {
  // No generator has no send type, as "GenYieldOf" has no yield type; a "GenOnce" is never resumed with one.
  if (gen.Symbol == nullptr) { return TypeRef(); }
  return IsGenOnce(gen, scope)
    ? TypeRef::Of(*asts::generate::common_types_precompiled::VOID, scope)
    : gen.Symbol->TypeArgRef("Send");
}

auto spp::analyse::utils::marker_sups::IsGenOnce(
  TypeRef const &gen,
  Scope const &scope)
  -> bool {
  return gen.Symbol != nullptr and gen.IsA(
    *asts::generate::common_types_precompiled::GEN_ONCE, scope);
}

auto spp::analyse::utils::marker_sups::EnforceYieldTypeWithoutGenDone(
  TypeRef const &gen,
  Scope const &scope,
  Ast const &expr,
  const StrView what)
  -> void {
  //
  using type_compare::TypeEq;
  using type_members::VariantMemberRefs;
  const auto yield_ref = GenYieldOf(gen);
  if (yield_ref.Symbol == nullptr or IsGenOnce(gen, scope)) { return; }

  // A variant yield is checked member by member, as that is how
  // it is flattened into the result.
  const auto done_ref = TypeRef::Of(*asts::generate::common_types::GenDone(expr.PosStart()), scope);
  if (done_ref.Symbol == nullptr) { return; }
  auto members = VariantMemberRefs(yield_ref, scope);
  if (members.empty()) { members.emplace_back(yield_ref); }

  const auto holds_done = genex::any_of(
    members, [&](auto const &m) { return m.Symbol != nullptr and TypeEq(m, done_ref, scope, scope); });
  if (holds_done) {
    Raise<errors::SppYieldTypeContainsGenDoneError>(ERR_ARGS(expr, ErrTypeAt(yield_ref, expr, scope), what));
  }
}

auto spp::analyse::utils::marker_sups::FindTrySup(
  TypeRef const &ref,
  ExpressionAst const &expr,
  FuncRef<Shared<TypeAst>()> spell,
  ScopeManager const &sm,
  StrView what,
  const bool raise)
  -> TypeRef {
  // Generic types are not Try types, so return nullptr.
  // Todo: Like Copy, can we rely on constraints here? Add
  //  unit tests.
  const auto type_sym = ref.Symbol;
  if (type_sym == nullptr or type_sym->IsGn()) { return TypeRef(); }

  // Search the type itself, then its super classes by symbol, for a direct try type.
  const auto try_type_candidates = FindMarkerSups(
    ref, *sm.CurrentScope, [&](TypeRef const &t) { return type_predicates::IsTypeTry(t, *sm.CurrentScope); });

  // If there are no Try super types, then the try type cannot
  // be obtained, so either throw an error or return nullptr.
  if (try_type_candidates.empty()) {
    if (raise) {
      const auto type = spell();
      Raise<errors::SppExpressionNotTryError>(ERR_ARGS(expr, *type));
    }
    return TypeRef();
  }

  // If there are more than 1 Try super types, then the Try
  // type would be ambiguous, so either throw an error or
  // return nullptr.
  if (try_type_candidates.size() > 1) {
    if (raise) {
      const auto type = spell();
      Raise<errors::SppExpressionAmbiguousTryError>(ERR_ARGS(expr, *type, what));
    }
    return TypeRef();
  }

  return try_type_candidates[0];
}

auto spp::analyse::utils::marker_sups::FindFwdSups(
  TypeRef const &ref,
  Scope const &scope)
  -> Pair<TypeRef, TypeRef> {
  //
  using asts::generate::common_types_precompiled::FWD_MUT;
  using asts::generate::common_types_precompiled::FWD_REF;

  // Generic types do not have forward types, so return nullptr.
  if (ref.Symbol == nullptr or ref.Symbol->IsGn() or ref.Symbol->LinkedScope == nullptr) { return {}; }

  // The first FwdRef and the first FwdMut, searching the type (by value) and then its super classes.
  const auto self = ref.WithoutConvention();
  const auto first = [&](TypeAst const &marker) -> TypeRef {
    const auto found = FindMarkerSups(self, scope, [&](TypeRef const &t) { return t.IsA(marker, scope); });
    return found.empty() ? TypeRef() : found[0];
  };
  return {first(*FWD_REF), first(*FWD_MUT)};
}

auto spp::analyse::utils::marker_sups::FwdTargetOf(
  TypeRef const &fwd)
  -> TypeRef {
  return fwd.Symbol != nullptr ? fwd.Symbol->TypeArgRef("T") : TypeRef();
}

auto spp::analyse::utils::marker_sups::BorrowForwardTarget(
  TypeRef const &borrow, Scope const &scope)
  -> TypeRef {
  if (borrow.Conv != asts::ConventionTag::REF and borrow.Conv != asts::ConventionTag::MUT) { return {}; }
  const auto [fwd_ref, fwd_mut] = FindFwdSups(borrow, scope);
  return FwdTargetOf(borrow.Conv == asts::ConventionTag::REF ? fwd_ref : fwd_mut);
}

auto spp::analyse::utils::marker_sups::BuildFwdCall(
  ExpressionAst const &receiver,
  TypeRef const &receiver_ref,
  ScopeManager &sm,
  CompilerMetaData &meta,
  Opt<IdentifierAst const&> member)
  -> Unique<PostfixExpressionAst> {
  // The built call shares the analysed receiver ("OperandRefAst").
  if (not CanForward(receiver_ref, *sm.CurrentScope)) { return nullptr; }
  return BuildFwdCall(AstClone(&receiver), receiver_ref, sm, meta, member);
}

auto spp::analyse::utils::marker_sups::BuildFwdCall(
  Unique<ExpressionAst> &&receiver,
  TypeRef const &receiver_ref,
  ScopeManager &sm,
  CompilerMetaData &meta,
  Opt<IdentifierAst const&> member)
  -> Unique<PostfixExpressionAst> {
  // A type forwards by superimposing "FwdRef" or "FwdMut", whose coroutines are "fwd_ref" and "fwd_mut".
  if (not CanForward(receiver_ref, *sm.CurrentScope)) { return nullptr; }
  const auto [fwd_ref, fwd_mut] = FindFwdSups(receiver_ref, *sm.CurrentScope);
  const auto fwd_ref_target = FwdTargetOf(fwd_ref);
  const auto fwd_mut_target = FwdTargetOf(fwd_mut);

  // Which of the two is taken follows the receiver's own convention: a value borrowed mutably forwards to a mutable
  // borrow of what it points at. Preferring the immutable one unconditionally turned a "&mut" receiver into a "&"
  // yield, which is what a mutable forward was for in the first place. So does what is reached through it: a method
  // every overload of which takes "&mut self" ("v[mut i]", "index_mut") needs a mutable borrow of the forwarded-to
  // value, whatever holds the receiver; whether that may be borrowed mutably is then the "fwd_mut" call's to check.
  // Fall back to whichever exists when the preferred one does not.
  const auto wants_mut = fwd_mut_target.Symbol != nullptr
    and (receiver_ref.Conv == ConventionTag::MUT or MemberNeedsMut(member, fwd_mut_target, sm, meta));

  // Build "<receiver>.fwd_ref()". The forwarding coroutines return a "GenOnce", so the call resumes itself and the
  // expression evaluates to the borrow of the forwarded-to value.
  auto field_name = MakeUnique<IdentifierAst>(
    receiver->PosStart(), wants_mut or fwd_ref_target.Symbol == nullptr ? "fwd_mut" : "fwd_ref");
  auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    nullptr, std::move(field_name));

  // The receiver is analysed already, so the call does not analyse it again (that would open its scopes twice).
  auto member_access = PostfixExpressionAst::NewOverAnalysedLhs(
    std::move(receiver), std::move(field));
  auto func_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, nullptr, nullptr);
  meta.Facts->Forwarding.Mark(*func_call);
  auto fwd_call = MakeUnique<PostfixExpressionAst>(
    std::move(member_access), std::move(func_call));

  // Analyse the built call, so that it can be inferred from and generated like any other analysed expression.
  fwd_call->Stage7_AnalyseSemantics(sm, meta);
  return fwd_call;
}

auto spp::analyse::utils::marker_sups::CanForward(
  TypeRef const &receiver_ref,
  Scope const &scope)
  -> bool {
  const auto [fwd_ref, fwd_mut] = FindFwdSups(receiver_ref, scope);
  return FwdTargetOf(fwd_ref).Symbol != nullptr or FwdTargetOf(fwd_mut).Symbol != nullptr;
}
