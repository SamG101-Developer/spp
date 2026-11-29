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
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import spp.utils.types;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, BareOf);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterRequiredAst);
use_alias(spp::asts, FunctionParameterSelfAst);
use_alias(spp::asts, FunctionPrototypeAst);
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

auto spp::analyse::utils::fn_signatures::SigTermsOf(
  FunctionPrototypeAst const &fn_a, Scope const &scope_a,
  FunctionPrototypeAst const &fn_b, Scope const &scope_b)
  -> Opt<SigTerms> {
  auto subst_a = GenericSubst();
  auto subst_b = GenericSubst();

  auto const *const a_self = scope_a.FindSelfSymbol();
  auto const *const a_cls = a_self != nullptr ? a_self->AsBound() : nullptr;
  const auto self_id = a_cls != nullptr and a_cls->Type != nullptr
    ? BareOf(scope_a.TypeIdOfSymbol(*a_cls))
    : nullptr;
  if (self_id != nullptr) {
    subst_a.TypeParams.emplace_back(0, self_id);
    subst_b.TypeParams.emplace_back(0, self_id);
  }

  // "fn_b"'s parameter named "name": a parameter, or a binding of one to nothing yet; one bound to a type is keyed
  // as that type already, so has nothing to rename.
  const auto b_param = [&](TypeIdentifierAst const &name) -> std::uint64_t {
    auto const *const param = scope_b.FindTypeSymbol(&name);
    if (param == nullptr or param->ParamId() == 0) { return 0; }
    if (param->Kind == TypeKind::GnTypeArg and param->AsBound() != param) { return 0; }
    return param->ParamId();
  };
  const auto bind_b = [&](const std::uint64_t pid, const TypeId value) {
    if (pid == 0 or value == nullptr) { return; }
    for (auto const &[p, _] : subst_b.TypeParams) { if (p == pid) { return; } }
    subst_b.TypeParams.emplace_back(pid, value);
  };

  const auto own_params = [](FunctionPrototypeAst const &f) {
    return f.GnParamGroup->Params
      | genex::views::ptr
      | genex::views::filter([](auto const *p) { return not p->IsInherited; })
      | genex::to<Vec>();
  };
  const auto own_a = own_params(fn_a);
  const auto own_b = own_params(fn_b);
  for (auto i = 0uz; i < own_a.size() and i < own_b.size(); ++i) {
    if (own_a[i]->IsTypeParam() != own_b[i]->IsTypeParam()) { return Nullopt; }
    if (own_a[i]->IsVariadic() != own_b[i]->IsVariadic()) { return Nullopt; }
    if (own_b[i]->IsTypeParam()) {
      auto const *const a_param = scope_a.FindTypeSymbol(own_a[i]->Name.get());
      if (a_param == nullptr) { continue; }
      bind_b(b_param(*own_b[i]->Name->As<TypeIdentifierAst>()), scope_a.TypeIdOfSymbol(*a_param));
      continue;
    }
    auto const *const b_var = scope_b.FindVarSymbol(IdentifierAst::FromType(*own_b[i]->Name).get());
    auto const *const a_var = scope_a.FindVarSymbol(IdentifierAst::FromType(*own_a[i]->Name).get());
    if (b_var == nullptr or b_var->ParamId() == 0 or a_var == nullptr) { continue; }
    subst_b.CompParams.emplace_back(b_var->ParamId(), scope_a.CompIdOfSymbol(*a_var));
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
    auto const *const super_sym = TypeRef::Of(*a_ext->SuperCls, scope_a).Symbol;
    const auto super_id = super_sym != nullptr ? scope_a.TypeIdOfSymbol(*super_sym) : nullptr;
    const auto b_pattern = scope_b.TypeIdOf(*AstName(b_block));
    auto inferred = GenericSubst();
    if (super_id != nullptr and b_pattern != nullptr
      and scopes::UnifyTypeIds(BareOf(super_id), b_pattern, scope_a, scope_b, inferred, false, false)) {
      auto self_subst = GenericSubst();
      self_subst.TypeParams.emplace_back(0, self_id);
      for (auto const &[pid, val] : inferred.TypeParams) { bind_b(pid, SubstituteTypeId(val, self_subst)); }
    }
  }
  // Sibling blocks of one type ("sup X[a] ext From[X[b]]" twice): "fn_b"'s block's generics in "fn_a"'s block's terms,
  // as its own generics are by position, so a parameter only a call binds is one with its twin.
  if (a_block_scope != nullptr and b_block_scope != nullptr and a_block_scope != b_block_scope) {
    if (const auto sibling = sup_blocks::BlockBinding(*a_block_scope, *b_block_scope); sibling.has_value()) {
      for (auto const &[pid, val] : sibling->TypeParams) { bind_b(pid, val); }
      for (auto const &[pid, val] : sibling->CompParams) {
        if (genex::none_of(subst_b.CompParams, [&](auto const &c) { return c.first == pid; })) {
          subst_b.CompParams.emplace_back(pid, val);
        }
      }
    }
  }
  if (self_id != nullptr) {
    for (auto &generic : scope_b.GetGns()) {
      if (generic->KeywordName() == nullptr or generic->IsCompArg() or not generic->TypeVal->IsSelfType()) {
        continue;
      }
      bind_b(b_param(*generic->KeywordName()->LastTypePart()), self_id);
    }
  }
  return SigTerms{scope_a, scope_b, std::move(subst_a), std::move(subst_b)};
}

auto spp::analyse::utils::fn_signatures::CheckForConflictingOverload(
  Scope const &this_scope, Scope const *target_scope,
  FunctionPrototypeAst const &new_fn, ScopeManager &sm,
  CompilerMetaData *meta) -> Pair<FunctionPrototypeAst*, Scope const*> {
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
  if (not terms.has_value() or not terms->Same(*fn_a.ReturnType, *fn_b.ReturnType)) { return Nullopt; }

  // Position by position: a pair of the same type is one a call cannot tell apart; any other parameter, either side's,
  // has to be optional for a call to reach both.
  auto const &params_a = fn_a.FnParamGroup->Params;
  auto const &params_b = fn_b.FnParamGroup->Params;
  auto same_a = Vec<FunctionParameterAst const*>();
  auto same_b = Vec<FunctionParameterAst const*>();
  for (auto i = 0uz; i < std::max(params_a.size(), params_b.size()); ++i) {
    auto const *const p = i < params_a.size() ? params_a[i].get() : nullptr;
    auto const *const q = i < params_b.size() ? params_b[i].get() : nullptr;
    if (p != nullptr and q != nullptr and terms->Same(*p->Type, *q->Type, true)) {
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
  auto const &scope_a = *fn_a.GetNonGnImpl()->GetAstScope();
  auto const &scope_b = *fn_b.GetNonGnImpl()->GetAstScope();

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
    const auto p_id = scope_a.TypeIdOf(*params_a[i]->Type->WithoutConvention());
    const auto q_id = scope_b.TypeIdOf(*params_b[i]->Type->WithoutConvention());
    if (p_id == nullptr or q_id == nullptr
      or not scopes::UnifyTypeIds(p_id, q_id, scope_a, scope_b, bindings, false, true)) { return false; }
  }

  // Their own generics by position, as "SigTermsOf" renames them, so one no parameter binds ("g[cmp n: U32 and n > 0]
  // ()", "f[T: A]()") is compared too: a type parameter meeting the other's constraints, a comp one the other's
  // constraint, checked once every binding is in. A pack's are not compared.
  const auto own = [](FunctionPrototypeAst const &f) {
    return f.GnParamGroup->Params
      | genex::views::ptr
      | genex::views::filter([](auto const *p) { return not p->IsInherited and not p->IsVariadic(); })
      | genex::to<Vec>();
  };
  const auto own_a = own(*fn_a.GetNonGnImpl());
  const auto own_b = own(*fn_b.GetNonGnImpl());
  for (auto i = 0uz; i < own_a.size() and i < own_b.size(); ++i) {
    if (own_a[i]->IsTypeParam() != own_b[i]->IsTypeParam()) { return false; }
    if (own_a[i]->IsTypeParam()) {
      auto const *const a_sym = scope_a.FindTypeSymbol(own_a[i]->Name.get());
      auto const *const b_sym = scope_b.FindTypeSymbol(own_b[i]->Name.get());
      if (a_sym == nullptr or b_sym == nullptr or not scopes::UnifyTypeIds(
        scope_a.TypeIdOfSymbol(*a_sym), scope_b.TypeIdOfSymbol(*b_sym), scope_a, scope_b, bindings, false, true)) {
        return false;
      }
      continue;
    }
    auto const *const a_var = scope_a.FindVarSymbol(IdentifierAst::FromType(*own_a[i]->Name).get());
    auto const *const b_var = scope_b.FindVarSymbol(IdentifierAst::FromType(*own_b[i]->Name).get());
    if (a_var == nullptr or b_var == nullptr) { return false; }
    const auto b_id = b_var->ParamId();
    if (genex::none_of(bindings.CompParams, [&](auto const &binding) { return binding.first == b_id; })) {
      bindings.CompParams.emplace_back(b_id, scope_a.CompIdOfSymbol(*a_var));
    }
  }
  return scopes::CompBindingsMeetConstraints(bindings);
}

auto spp::analyse::utils::fn_signatures::SameSignature(
  FunctionPrototypeAst const &fn_a, Scope const &scope_a,
  FunctionPrototypeAst const &fn_b, Scope const &scope_b) -> bool {
  // The names must match. Note that the "cmp" state does
  // NOT have to match.
  if (*fn_a.Name != *fn_b.Name) { return false; }

  // The same number of parameters, with the same names.
  const auto params_a = fn_a.FnParamGroup->GetNonSelfParams();
  const auto params_b = fn_b.FnParamGroup->GetNonSelfParams();
  if (params_a.size() != params_b.size()) { return false; }
  for (auto const &[p, q] : genex::views::zip(params_a, params_b)) {
    if (not genex::equals(p->ExtractNames(), q->ExtractNames(), {}, genex::meta::deref, genex::meta::deref)) {
      return false;
    }
  }

  // All parameters must have the same types, read in "fn_a"'s terms.
  const auto terms = SigTermsOf(fn_a, scope_a, fn_b, scope_b);
  if (not terms.has_value()) { return false; }
  for (auto const &[p, q] : genex::views::zip(params_a, params_b)) {
    if (not terms->Same(*p->Type, *q->Type)) { return false; }
  }

  // The function type (subroutine vs coroutine) must match, as must the "self" parameters' conventions.
  if (fn_a.TokFun->TokenType != fn_b.TokFun->TokenType) { return false; }
  auto const *const self_a = fn_a.FnParamGroup->GetSelfParam();
  auto const *const self_b = fn_b.FnParamGroup->GetSelfParam();
  if ((self_a == nullptr) != (self_b == nullptr)) { return false; }
  auto const *const conv_a = self_a != nullptr ? self_a->Conv.get() : nullptr;
  auto const *const conv_b = self_b != nullptr ? self_b->Conv.get() : nullptr;
  if (conv_a != nullptr ? *conv_a != conv_b : conv_b != nullptr) { return false; }

  // The return type may narrow what the other promises ("fn_a" is the override or implementation): whatever it
  // returns must be taken where the other's return type is wanted. Compared as identities in "fn_a"'s terms; two that
  // differ are checked by assignment, each made where it is not yet ("TypeRef::Substitute").
  const auto ret_of = [&scope_a](FunctionPrototypeAst const &fn, Scope const &scope, GenericSubst const &subst) {
    auto const &ret = *fn.ReturnType;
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
  if (terms->Same(*fn_a.ReturnType, *fn_b.ReturnType)) { return true; }
  const auto ret_a = ret_of(fn_a, scope_a, terms->SubstA);
  const auto ret_b = ret_of(fn_b, scope_b, terms->SubstB);
  if (ret_a.Id == nullptr or ret_b.Id == nullptr) { return false; }
  return ret_a.SameAs(ret_b) or type_compare::Assignable(ret_b, ret_a, scope_a, scope_a);
}

auto spp::analyse::utils::fn_signatures::CheckForConflictingOverride(
  Scope const &this_scope, Scope const *target_scope,
  FunctionPrototypeAst const &new_fn, ScopeManager &sm,
  CompilerMetaData *meta)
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
