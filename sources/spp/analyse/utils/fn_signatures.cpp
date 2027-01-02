module;
#include <spp/macros.hpp>

module spp.analyse.utils.fn_signatures;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_compare;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_required_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import spp.utils.types;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, BareOf);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, GnId);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterGroupAst);
use_alias(spp::asts, FunctionParameterRequiredAst);
use_alias(spp::asts, FunctionParameterSelfAst);
use_alias(spp::asts, FunctionParameterVariadicAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::fn_signatures {
  namespace {
    /**
     * Two prototypes read in one set of terms ("IdTermsOf": the second's generics renamed to the first's), so a type
     * of either is compared with the other's by identity: each keyed where it is written, then substituted.
     */
    struct SigTerms {
      Scope const &ScopeA;
      Scope const &ScopeB;
      GenericSubst SubstA;
      GenericSubst SubstB;

      auto IdA(TypeAst const &type) const -> TypeId {
        return SubstituteTypeId(ScopeA.TypeIdOf(type), SubstA);
      }

      auto IdB(TypeAst const &type) const -> TypeId {
        return SubstituteTypeId(ScopeB.TypeIdOf(type), SubstB);
      }

      /// Whether "a" (of the first) and "b" (of the second) are one type. With "any_borrow", a borrow is the same
      /// as a borrow of either kind ("&Bool" and "&mut Bool", which a call cannot choose between), and a value only a
      /// value.
      auto Same(TypeAst const &a, TypeAst const &b, const bool any_borrow = false) const -> bool {
        if (any_borrow and (a.GetConvention() == nullptr) != (b.GetConvention() == nullptr)) { return false; }
        const auto id_a = any_borrow ? IdA(*a.WithoutConvention()) : IdA(a);
        const auto id_b = any_borrow ? IdB(*b.WithoutConvention()) : IdB(b);
        return id_a != nullptr and id_a == id_b;
      }
    };
  }

  /// A function's own generic parameters, not those it inherits from its "sup" block, in order; its pack's too when
  /// "with_pack".
  static auto OwnGnParams(
    FunctionPrototypeAst const &fn, bool with_pack) -> Vec<GenericParameterAst*>;

  /// A function's parameters a call gives a value to: one of type "Void" is none, and an earlier function has had its
  /// own taken out already ("RemoveVoidParams"), where the one being declared has not.
  static auto ValueParams(
    FunctionPrototypeAst const &fn, Scope const &scope) -> Vec<FunctionParameterAst const*>;

  /**
   * How to read two functions' types in "fn_a"'s terms, as substitutions over "TypeId"s ("SigTerms::SubstA" for
   * "fn_a"'s own types, "SubstB" for "fn_b"'s). "Self" is the type implementing them both (the class "fn_a" is
   * written for).
   * "fn_b"'s own generic parameters are "fn_a"'s, by position: a signature is the same up to renaming them. "fn_b"'s
   * block's parameters are what the class "fn_a" is written for binds them to, where "fn_b" leaves them unbound: its
   * block is matched against the super class the implementer extends, as a receiver binds a block's generics
   * ("sup [Rhs] Eq[Rhs]" against "ext Eq", which is "Eq[Rhs=Self]" with its default filled); and a parameter "fn_b"'s
   * scope binds to "Self" ("Ret" of "BitAnd[Rhs=Self, Ret=Self]") is the implementer too. None when their own
   * generics differ in kind (type or comp, a pack or one: "..xs: Ts" takes a mix of types, "..xs: T" one), or a part
   * does not key.
   */
  static auto SigTermsOf(
    FunctionPrototypeAst const &fn_a, Scope const &scope_a,
    FunctionPrototypeAst const &fn_b, Scope const &scope_b)
    -> Opt<SigTerms>;
}

auto spp::analyse::utils::fn_signatures::OwnGnParams(
  FunctionPrototypeAst const &fn, const bool with_pack) -> Vec<GenericParameterAst*> {
  return fn.GnParamGroup->Params
    | genex::views::ptr
    | genex::views::filter([with_pack](auto const *p) { return not p->IsInherited and (with_pack or not p->IsVariadic()); })
    | genex::to<Vec>();
}

auto spp::analyse::utils::fn_signatures::ValueParams(
  FunctionPrototypeAst const &fn, Scope const &scope) -> Vec<FunctionParameterAst const*> {
  return fn.FnParamGroup->Params
    | genex::views::ptr
    | genex::views::filter([&scope](auto const *p) { return not FunctionParameterGroupAst::IsVoidParam(*p, scope); })
    | genex::views::transform([](auto const *p) -> FunctionParameterAst const* { return p; })
    | genex::to<Vec>();
}

auto spp::analyse::utils::fn_signatures::SigTermsOf(
  FunctionPrototypeAst const &fn_a, Scope const &scope_a,
  FunctionPrototypeAst const &fn_b, Scope const &scope_b)
  -> Opt<SigTerms> {
  fn_a.QueryTypes();
  fn_b.QueryTypes();
  auto subst_a = GenericSubst();
  auto subst_b = GenericSubst();

  auto const *const a_self = scope_a.FindSelfSymbol();
  auto const *const a_cls = a_self != nullptr ? a_self->AsBound() : nullptr;
  const auto self_id = a_cls != nullptr and a_cls->Type != nullptr
    ? BareOf(scope_a.TypeIdOfSymbol(*a_cls))
    : nullptr;
  subst_a.Bind(0, self_id);
  subst_b.Bind(0, self_id);

  // "fn_b"'s parameter named "name": a parameter, or a binding of one to "Self" (pinned here, to "fn_a"'s); any
  // other binding (a type, another parameter, a pack's list) is keyed as what it binds already, so has nothing to
  // rename.
  const auto b_param = [&](TypeIdentifierAst const &name) -> std::uint64_t {
    auto const *const param = scope_b.FindTypeSymbol(name);
    if (param == nullptr or param->ParamId() == 0) { return 0; }
    if (param->IsBound() and not param->IsBoundToSelf()) { return 0; }
    return param->ParamId();
  };
  const auto bind_b = [&](const std::uint64_t pid, const GnId value) {
    if (pid != 0 and not subst_b.Has(pid)) { subst_b.Bind(pid, value); }
  };

  const auto own_a = OwnGnParams(fn_a, true);
  const auto own_b = OwnGnParams(fn_b, true);
  for (auto i = 0uz; i < own_a.size() and i < own_b.size(); ++i) {
    if (own_a[i]->IsTypeParam() != own_b[i]->IsTypeParam()) { return Nullopt; }
    if (own_a[i]->IsVariadic() != own_b[i]->IsVariadic()) { return Nullopt; }
    if (own_b[i]->IsTypeParam()) {
      auto const *const a_param = scope_a.FindTypeSymbol(FromPtr(own_a[i]->Name.get()));
      if (a_param == nullptr) { continue; }
      bind_b(b_param(*own_b[i]->Name->As<TypeIdentifierAst>()), scope_a.TypeIdOfSymbol(*a_param));
      continue;
    }
    auto const *const b_var = scope_b.FindVarSymbol(FromPtr(IdentifierAst::FromType(*own_b[i]->Name).get()));
    auto const *const a_var = scope_a.FindVarSymbol(FromPtr(IdentifierAst::FromType(*own_a[i]->Name).get()));
    // As "b_param": a bound one is keyed as its value already.
    if (b_var == nullptr or b_var->ParamId() == 0 or b_var->IsBound() or a_var == nullptr) { continue; }
    bind_b(b_var->ParamId(), scope_a.CompIdOfSymbol(*a_var));
  }

  // The blocks each method was written in (a method's own "sup $F ext FunXxx" block is not one).
  auto const *const b_block_scope = sup_blocks::EnclosingSupBlock(scope_b);
  auto *const b_block = b_block_scope != nullptr ? b_block_scope->AstNode : nullptr;
  auto const *const a_block_scope = sup_blocks::EnclosingSupBlock(scope_a);
  auto const *const a_ext = a_block_scope != nullptr
    ? AstAs<SupPrototypeExtensionAst>(a_block_scope->AstNode)
    : nullptr;
  if (self_id != nullptr and b_block != nullptr and a_ext != nullptr) {
    // "fn_b"'s block's generics bound off "fn_a"'s super class, "Self" in what they bind read as "fn_a"'s.
    const auto super_id = TypeRef::Of(*a_ext->SuperCls, scope_a).Id;
    const auto b_pattern = scope_b.TypeIdOf(*AstName(*b_block));
    auto inferred = GenericSubst();
    if (super_id != nullptr and b_pattern != nullptr
      and scopes::UnifyTypeIds(BareOf(super_id), b_pattern, scope_a, scope_b, inferred, false, false)) {
      auto self_subst = GenericSubst();
      self_subst.Bind(0, self_id);
      // Todo: only the type parameters the pattern binds are taken; a comp one it binds is not (asymmetric).
      inferred.ForEach([&](const std::uint64_t pid, const GnId val) {
        if (val.IsType()) { bind_b(pid, SubstituteTypeId(val.Type, self_subst)); }
      });
    }
  }
  // Sibling blocks of one type ("sup X[a] ext From[X[b]]" twice): "fn_b"'s block's generics in "fn_a"'s block's terms,
  // as its own generics are by position, so a parameter only a call binds is one with its twin.
  if (a_block_scope != nullptr and b_block_scope != nullptr and a_block_scope != b_block_scope) {
    if (const auto sibling = sup_blocks::BlockBinding(*a_block_scope, *b_block_scope); sibling.has_value()) {
      sibling->ForEach(bind_b);
    }
  }
  if (self_id != nullptr) {
    // A binding of "fn_b"'s scope to "Self" names "fn_a"'s "Self" there.
    for (auto const &gn : scope_b.BoundGns()) {
      if (gn.Type == nullptr) { continue; }
      auto const *const linked = gn.Type->LinkedSymbol();
      const auto is_self = linked != gn.Type ? linked->IsSelf() : gn.Type->IsBoundToSelf();
      if (is_self) { bind_b(b_param(*gn.Type->Name), self_id); }
    }
  }
  return SigTerms{scope_a, scope_b, std::move(subst_a), std::move(subst_b)};
}

auto spp::analyse::utils::fn_signatures::CheckForConflictingOverload(
  Scope const &this_scope, Opt<Scope const&> target_scope,
  FunctionPrototypeAst const &new_fn, ScopeManager &sm,
  CompilerMetaData &meta) -> Pair<FunctionPrototypeAst*, Scope const*> {
  //

  // Get the methods that belong to this type, or any
  // of its supertypes.
  const auto existing = overload_resolution::GetAllFnScopes(*new_fn.Name, target_scope, sm, meta);

  // Check for an overload conflict with all functions
  // of the same name.
  for (auto const &[old_scope, old_fn, _1, _2] : existing) {
    // Ignore the same object. A method it overrides on a base
    // class is not among them: "GetAllFnScopes" applies overrides.
    if (old_fn == &new_fn) { continue; }

    // Two a call takes alike conflict only when neither is the narrower: their blocks and constraints accept the same
    // calls. Otherwise a call both take makes the narrower ("IsWithin"), and one neither is within is ambiguous only
    // where both apply ("sup_attachment::SettleMemberClashes").
    const auto alike = CallsAlike(new_fn, this_scope, *old_fn, *old_scope);
    if (alike.has_value() and IsWithin(new_fn, alike->first, *old_fn, alike->second)
      and IsWithin(*old_fn, alike->second, new_fn, alike->first)) {
      return {old_fn, old_scope};
    }
  }
  return {nullptr, nullptr};
}

auto spp::analyse::utils::fn_signatures::CallsAlike(
  FunctionPrototypeAst const &fn_a, Scope const &scope_a,
  FunctionPrototypeAst const &fn_b, Scope const &scope_b)
  -> Opt<Pair<Vec<FunctionParameterAst const*>, Vec<FunctionParameterAst const*>>> {
  // As many generics of each kind: a call writing them tells the two apart by count.
  if (fn_a.GnParamGroup->GetTypeParams().size() != fn_b.GnParamGroup->GetTypeParams().size()) { return Nullopt; }
  if (fn_a.GnParamGroup->GetCompParams().size() != fn_b.GnParamGroup->GetCompParams().size()) { return Nullopt; }

  // Compared with "fn_b"'s generics renamed to "fn_a"'s ("f[T](a: T)" and "f[U](a: U)" are alike), and parameters
  // with either borrow as the same: a call cannot choose between "&Bool" and "&mut Bool", but can between "T" and
  // "&T". A return type keeps its convention, as return types overload.
  const auto terms = SigTermsOf(fn_a, scope_a, fn_b, scope_b);
  if (not terms.has_value() or not terms->Same(*fn_a.ReturnType.Get(), *fn_b.ReturnType.Get())) { return Nullopt; }

  // Position by position: a pair of the same type is one a call cannot tell apart; any other parameter, either side's,
  // has to be optional for a call to reach both.
  const auto params_a = ValueParams(fn_a, scope_a);
  const auto params_b = ValueParams(fn_b, scope_b);
  auto same_a = Vec<FunctionParameterAst const*>();
  auto same_b = Vec<FunctionParameterAst const*>();
  for (auto i = 0uz; i < std::max(params_a.size(), params_b.size()); ++i) {
    auto const *const p = i < params_a.size() ? params_a[i] : nullptr;
    auto const *const q = i < params_b.size() ? params_b[i] : nullptr;
    if (p != nullptr and q != nullptr and terms->Same(*p->Type.Get(), *q->Type.Get(), true)) {
      if (p->To<FunctionParameterSelfAst>() == nullptr) {
        same_a.emplace_back(p);
        same_b.emplace_back(q);
      }
      continue;
    }
    if ((p != nullptr and p->To<FunctionParameterRequiredAst>() != nullptr)
      or (q != nullptr and q->To<FunctionParameterRequiredAst>() != nullptr)) { return Nullopt; }
  }
  return Pair{std::move(same_a), std::move(same_b)};
}

auto spp::analyse::utils::fn_signatures::IsWithin(
  FunctionPrototypeAst const &fn_a, Vec<FunctionParameterAst const*> const &params_a,
  FunctionPrototypeAst const &fn_b, Vec<FunctionParameterAst const*> const &params_b) -> bool {
  // Each read in its template, whose generics are parameters with their constraints.
  auto const &scope_a = *fn_a.Template()->GetAstScope();
  auto const &scope_b = *fn_b.Template()->GetAstScope();

  // A method's block first: what it binds of "fn_b"'s block's generics, its parameters' types must agree with.
  auto bindings = GenericSubst();
  auto const *const block_a = sup_blocks::EnclosingSupBlock(scope_a);
  auto const *const block_b = sup_blocks::EnclosingSupBlock(scope_b);
  if (block_a != nullptr and block_b != nullptr and not sup_blocks::IsWithin(*block_a, *block_b, bindings)) {
    return false;
  }
  // A borrow of either kind is the same parameter: a call cannot choose between "&Bool" and "&mut Bool".
  for (auto i = 0uz; i < params_a.size() and i < params_b.size(); ++i) {
    if (params_a[i] == nullptr or params_b[i] == nullptr) { continue; }
    const auto p_id = scope_a.TypeIdOf(*params_a[i]->Type.Get()->WithoutConvention());
    const auto q_id = scope_b.TypeIdOf(*params_b[i]->Type.Get()->WithoutConvention());
    if (p_id == nullptr or q_id == nullptr
      or not scopes::UnifyTypeIds(p_id, q_id, scope_a, scope_b, bindings, false, true)) { return false; }
  }

  // Their own generics by position, as "SigTermsOf" renames them, where no parameter's type bound one ("g[cmp n: U32
  // and n > 0]()", "f[T: A]()"): a type parameter meeting the other's constraints, a comp one the other's constraint,
  // checked once every binding is in. One bound already need not be its twin: "g[T](a: Pair[T])" is within "g[T](a:
  // T)". A pack's are not compared.
  const auto own_a = OwnGnParams(*fn_a.Template(), false);
  const auto own_b = OwnGnParams(*fn_b.Template(), false);
  for (auto i = 0uz; i < own_a.size() and i < own_b.size(); ++i) {
    if (own_a[i]->IsTypeParam() != own_b[i]->IsTypeParam()) { return false; }
    if (own_a[i]->IsTypeParam()) {
      auto const *const a_sym = scope_a.FindTypeSymbol(FromPtr(own_a[i]->Name.get()));
      auto const *const b_sym = scope_b.FindTypeSymbol(FromPtr(own_b[i]->Name.get()));
      if (a_sym == nullptr or b_sym == nullptr) { return false; }
      if (bindings.Has(b_sym->ParamId())) { continue; }
      if (not scopes::UnifyTypeIds(
        scope_a.TypeIdOfSymbol(*a_sym), scope_b.TypeIdOfSymbol(*b_sym), scope_a, scope_b, bindings, false, true)) {
        return false;
      }
      continue;
    }
    auto const *const a_var = scope_a.FindVarSymbol(FromPtr(IdentifierAst::FromType(*own_a[i]->Name).get()));
    auto const *const b_var = scope_b.FindVarSymbol(FromPtr(IdentifierAst::FromType(*own_b[i]->Name).get()));
    if (a_var == nullptr or b_var == nullptr) { return false; }
    const auto b_id = b_var->ParamId();
    if (not bindings.Has(b_id)) { bindings.Bind(b_id, scope_a.CompIdOfSymbol(*a_var)); }
  }
  return scopes::CompBindingsMeetConstraints(bindings);
}

auto spp::analyse::utils::fn_signatures::SameSignature(
  FunctionPrototypeAst const &fn_a, Scope const &scope_a,
  FunctionPrototypeAst const &fn_b, Scope const &scope_b) -> bool {
  // The names must match. Note that the "cmp" state does
  // NOT have to match.
  if (*fn_a.Name != *fn_b.Name) { return false; }

  // The same number of parameters, with the same names; a pattern's
  // hidden name says what it binds ("param_patterns"). A pack is as
  // many as it is bound to, each unnamed: "call_ref(&self, x: S32)"
  // overrides "call_ref(&self, ..args: Ts)" where "Ts" is "S32".
  const auto params_a = fn_a.FnParamGroup->GetNonSelfParams();
  const auto params_b = fn_b.FnParamGroup->GetNonSelfParams();
  const auto is_pack = [](auto const *param) { return param->template To<FunctionParameterVariadicAst>() != nullptr; };
  const auto expands = genex::any_of(params_a, is_pack) != genex::any_of(params_b, is_pack);
  if (not expands) {
    if (params_a.size() != params_b.size()) { return false; }
    for (auto const &[p, q] : genex::views::zip(params_a, params_b)) {
      if (*p->ExtractName() != *q->ExtractName()) { return false; }
    }
  }

  // All parameters must have the same types, read in "fn_a"'s terms.
  const auto terms = SigTermsOf(fn_a, scope_a, fn_b, scope_b);
  if (not terms.has_value()) { return false; }
  const auto ids_of = [&](auto const &params, auto const &id_of) {
    auto ids = Vec<TypeId>();
    for (auto const *param : params) {
      const auto id = id_of(*param->Type.Get());
      if (is_pack(param) and id != nullptr and scopes::IsPackTypeId(id)) {
        ids.append_range(scopes::HeaderOf(id).PackElements);
      }
      // One of any length ("..xs: S32") is no fixed parameter.
      else { ids.emplace_back(expands and is_pack(param) ? nullptr : id); }
    }
    return ids;
  };
  const auto ids_a = ids_of(params_a, [&](TypeAst const &type) { return terms->IdA(type); });
  const auto ids_b = ids_of(params_b, [&](TypeAst const &type) { return terms->IdB(type); });
  if (ids_a != ids_b or genex::contains(ids_a, nullptr)) { return false; }

  // The function type (subroutine vs coroutine) must match, as must the "self" parameters' conventions.
  if (fn_a.TokFun.Kind() != fn_b.TokFun.Kind()) { return false; }
  auto const *const self_a = fn_a.FnParamGroup->GetSelfParam();
  auto const *const self_b = fn_b.FnParamGroup->GetSelfParam();
  if ((self_a == nullptr) != (self_b == nullptr)) { return false; }
  auto const *const conv_a = self_a != nullptr ? self_a->Conv.get() : nullptr;
  auto const *const conv_b = self_b != nullptr ? self_b->Conv.get() : nullptr;
  if (conv_a != nullptr ? *conv_a != FromPtr(conv_b) : conv_b != nullptr) { return false; }

  // The return type may narrow what the other promises ("fn_a" is the override or implementation): whatever it
  // returns must be taken where the other's return type is wanted. Compared as identities in "fn_a"'s terms; two that
  // differ are checked by assignment, each made where it is not yet ("TypeRef::Substitute").
  const auto ret_of = [&scope_a](FunctionPrototypeAst const &fn, Scope const &scope, GenericSubst const &subst) {
    auto const &ret = *fn.ReturnType.Get();
    const auto id = scope.TypeIdOf(ret);
    const auto ref = TypeRef::Of(id, scope, ConventionTag::MOV, ret.IsNeverType());

    // An identity naming no one symbol until the substitution replaces it ("Self", parameter 0 read through the scope,
    // or a binding keyed whole, "Ret" bound to "Self") is read after it. Read as a type, so an instantiation not made
    // yet is made ("TypeRef::Of").
    if (ref.Id == nullptr and id != nullptr) {
      const auto substituted = scope_a.TypeAstOf(SubstituteTypeId(id, subst));
      return substituted != nullptr ? TypeRef::Of(*substituted, scope_a) : TypeRef();
    }
    return ref.Substitute(subst, scope_a, TypeRef::OnMissing::Make);
  };
  // The same identity in "fn_a"'s terms is the same type, made or not (as the parameters are compared).
  if (terms->Same(*fn_a.ReturnType.Get(), *fn_b.ReturnType.Get())) { return true; }
  const auto ret_a = ret_of(fn_a, scope_a, terms->SubstA);
  const auto ret_b = ret_of(fn_b, scope_b, terms->SubstB);
  if (ret_a.Id == nullptr or ret_b.Id == nullptr) { return false; }
  return ret_a.SameAs(ret_b) or type_compare::Assignable(ret_b, ret_a, scope_a, scope_a);
}

auto spp::analyse::utils::fn_signatures::CheckForConflictingOverride(
  Scope const &this_scope, Opt<Scope const&> target_scope,
  FunctionPrototypeAst const &new_fn, ScopeManager &sm,
  CompilerMetaData &meta)
  -> FunctionPrototypeAst* {
  // Get the existing functions that belong to this
  // type, or any of its supertypes.
  const auto existing = overload_resolution::GetAllFnScopes(*new_fn.Name, target_scope, sm, meta);

  // Check for an overload conflict with all functions
  // of the same name.
  for (auto const &[old_scope, old_fn, _1, _2] : existing) {
    // Ignore if the method is the same object.
    if (old_fn == &new_fn) { continue; }

    // The functions must have identical signatures to
    // conflict, so return the old function.
    if (SameSignature(new_fn, this_scope, *old_fn, *old_scope)) { return old_fn; }
  }

  return nullptr;
}
