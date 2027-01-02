module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.fn_values;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import spp.utils.types;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::asts, Ast);
use_alias(spp::asts, AstAs);
use_alias(spp::asts, AstBody);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::fn_values {
  /// "match" as a call with arguments of types "args" ranks it: the same type,
  /// one it widens into, or one that binds a generic.
  static auto RankFnValue(
    FnValueMatch const &match, Vec<TypeRef> const &args,
    Scope const &args_scope) -> overload_resolution::RankedOverload;

  /// What "match" gives its function's pack, if it has one.
  static auto PackOf(FnValueMatch const &match) -> Opt<packs::GivenPack const&>;
}

/// [CHECKED]
auto spp::analyse::utils::fn_values::FnBlockOf(
  Scope const &scope) -> Pair<SupPrototypeExtensionAst*, FunctionPrototypeAst*> {
  // Get the sup-ext node in the scope, and inspect its body.
  // Select the 1st child (the actual function from pre-
  // processing), and return it with the ext block.
  const auto ext = AstAs<SupPrototypeExtensionAst>(scope.AstNode);
  const auto body = ext != nullptr ? AstBody(FromPtr(ext)) : Vec<Ast*>();
  const auto proto = not body.empty() ? body[0]->To<FunctionPrototypeAst>() : nullptr;
  return {proto != nullptr ? ext : nullptr, proto};
}

auto spp::analyse::utils::fn_values::GetFnValueName(
  TypeRef const &type) -> Pair<Shared<IdentifierAst>, Scope const*> {
  // Only a function's own "$" mock names a function, and only held by value: a borrow of one is not that function.
  // A closure's mock is unnamed by definition (its function type is attached directly), and has no block to walk.
  const auto mock_sym = type.KindSymbol();
  if (mock_sym == nullptr or mock_sym->Kind != TypeKind::FnMock) { return {nullptr, nullptr}; }
  if (mock_sym->LinkedScope == nullptr) { return {nullptr, nullptr}; }

  // Iterate the scopes on the function type ie $Type,
  // extracting the function prototype out of it. Return
  // a match. Always only 1 sup-ext for the $Types, so
  // the name and scope are always correct here.
  for (auto const *ext_scope : mock_sym->LinkedScope->GetDirectSupScopes()) {
    const auto proto = FnBlockOf(*ext_scope).second;
    if (proto == nullptr) { continue; }

    // A method's overloads can be spread over several "sup" blocks
    // of its owner, so a non-generic owner's class scope is named,
    // which gathers the overloads from all of them.
    if (auto const *const owner_sym = sup_blocks::OwnerSymOf(*ext_scope->Parent); owner_sym != nullptr
      and not owner_sym->IsGn() and owner_sym->LinkedScope != nullptr and owner_sym->Type != nullptr
      and owner_sym->Type->GnParamGroup->Params.empty()) {
      return {proto->Name, owner_sym->LinkedScope};
    }
    return {proto->Name, ext_scope->Parent};
  }

  // No overload block: a closure's mock, which has no name.
  return {nullptr, nullptr};
}

auto spp::analyse::utils::fn_values::NamesFnInto(
  TypeRef const &mock, TypeRef const &func,
  Scope const &func_scope) -> bool {
  // The target has to be a function type held by value, and the
  // value a named function's mock.
  return func.Symbol != nullptr and not func.IsBorrowed() and not func.Symbol->IsMock()
    and type_predicates::IsTypeFunction(func, func_scope)
    and GetFnValueName(mock).first != nullptr;
}

auto spp::analyse::utils::fn_values::RankFnValue(
  FnValueMatch const &match, Vec<TypeRef> const &args,
  Scope const &args_scope) -> overload_resolution::RankedOverload {
  using overload_resolution::MatchRank;
  auto const &params = match.Proto->FnParamGroup->Params;
  auto ranked = overload_resolution::RankedOverload{match.Proto, {}, {}};
  for (auto i = 0uz; i < args.size(); ++i) {
    // A variadic parameter, the last, takes the rest.
    auto const *const param = params.empty() ? nullptr : params[std::min(i, params.size() - 1)].get();
    if (param == nullptr or param->To<asts::FunctionParameterSelfAst>() != nullptr) {
      ranked.Ranks.emplace_back(MatchRank::Exact);
      ranked.Params.emplace_back(nullptr);
      continue;
    }
    auto const &type = *param->Type.Get();
    const auto id = match.FnScope->TypeIdOf(type);
    ranked.Ranks.emplace_back(
      scopes::SubstituteTypeId(id, match.Bindings) != id
        ? MatchRank::Bound
        : type_compare::TypeEq(TypeRef::Of(type, *match.FnScope), args[i], *match.FnScope, args_scope)
        ? MatchRank::Exact
        : MatchRank::Widened);
    ranked.Params.emplace_back(param);
  }
  return ranked;
}

auto spp::analyse::utils::fn_values::PackOf(FnValueMatch const &match) -> Opt<packs::GivenPack const&> {
  return match.Pack.has_value() ? Opt<packs::GivenPack const&>(*match.Pack) : Nullopt;
}

auto spp::analyse::utils::fn_values::MatchFnValue(
  TypeRef const &mock, TypeRef const &func,
  Scope const &func_scope) -> Vec<FnValueMatch> {
  if (not NamesFnInto(mock, func, func_scope)) { return {}; }

  // The mock carries the superimposed function type of each overload.
  const auto mock_sym = mock.Symbol;
  const auto func_type_ast = func.Symbol->FqName();
  auto const &func_type = *func_type_ast;

  // Each overload attaches its own "sup $F ext FunXxx { fun ... }"
  // block to the mock. Its function type is compared along with the
  // ones above it, as a "FunRef" is also a "FunMut" and a "FunMov".
  auto matches = Vec<FnValueMatch>();
  const auto given = func.Symbol->TypeArgRef("Args");
  const auto args = given.Symbol != nullptr ? given.Symbol->TypeArgRefs() : Vec<TypeRef>();
  for (auto const *ext_scope : mock_sym->LinkedScope->GetDirectSupScopes()) {
    const auto [ext, proto] = FnBlockOf(*ext_scope);
    if (proto == nullptr) { continue; }
    auto const *const kind_sym = TypeRef::Of(*ext->SuperCls, *ext_scope).Symbol;
    if (kind_sym == nullptr or kind_sym->LinkedScope == nullptr) { continue; }

    // Checks whether the function types are compatible: a "FunRef" is also
    // a "FunMut" and a "FunMov", not the other way round. Asked of the
    // overload's own type, as "FunRef" extends them over a tuple of its
    // arguments ("sup [Out, ..Ts] FunRef[Tup[Ts], Out]"), not as a template.
    const auto target_kind = func_scope.FindHeadSymbol(func_type);
    if (target_kind == nullptr) { continue; }
    const auto target_tmpl = TypeRef::ForKindCheck(*target_kind, func_scope).Template();
    if (not type_predicates::IsOrExtendsTemplate(*kind_sym, *ext_scope, *target_tmpl)) { continue; }

    const auto own_generics = ext->SuperCls->LastTypePart()->GnArgGroup.get();
    const auto target_generics = func_type.WithoutConvention()->LastTypePart()->GnArgGroup.get();
    const auto own_args = own_generics->At("Args");
    const auto target_args = target_generics->At("Args");
    const auto own_out = own_generics->At("Out");
    const auto target_out = target_generics->At("Out");
    if (own_args == nullptr or own_out == nullptr or target_args == nullptr or target_out == nullptr) { continue; }

    // A variadic parameter of one element type ("..xs: S32") takes any number of arguments, which no function type's
    // "Args" says: only an unbound pack's open tuple does ("..xs: Ts"). So no function type holds this overload.
    if (proto->FnParamGroup->GetVariadicParam() != nullptr
      and not type_compare::IsOpenTuple(TypeRef::Of(*own_args->TypeVal, *ext_scope), *ext_scope)) { continue; }

    // A generic overload binds its own generics off the target,
    // by identity, which is why its own signature is the pattern.
    // Either way the signature is then checked exactly.
    auto const &own_params = proto->GnParamGroup->Params;
    auto inferred = scopes::GenericSubst();

    // A generic owner's parameters ("T" of "sup [T] Box[T]") are the overload's too, and the owner's instance this
    // mock belongs to ("Box[S32]::$new") has bound them already: they are taken from there, not from the target, so
    // the overload found is that instance's ("new[T=S32]").
    for (auto const &param : own_params) {
      if (param->IsCompParam()) {
        auto const *const sym = ext_scope->FindVarSymbol(FromPtr(IdentifierAst::FromType(*param->Name).get()));
        if (sym != nullptr and sym->Kind == VariableKind::GnCompArg) {
          inferred.Bind(sym->ParamId(), ext_scope->CompIdOfSymbol(*sym));
        }
        continue;
      }
      auto const *const sym = ext_scope->FindTypeSymbol(FromPtr(param->Name.get()));
      if (sym != nullptr and sym->Kind == TypeKind::GnTypeArg) {
        inferred.Bind(sym->ParamId(), ext_scope->TypeIdOfSymbol(*sym));
      }
    }
    if (not own_params.empty()) {
      const auto unify = [&](TypeAst const &target, TypeAst const &own) {
        const auto t = func_scope.TypeIdOf(target);
        const auto o = ext_scope->TypeIdOf(own);
        return t != nullptr and o != nullptr and scopes::UnifyTypeIds(t, o, func_scope, *ext_scope, inferred);
      };
      if (not unify(*target_args->TypeVal, *own_args->TypeVal) or not unify(*target_out->TypeVal, *own_out->TypeVal)) {
        continue;
      }
    }

    // Only its own generics, each of which has to be bound.
    const auto bindings = scopes::BindingsFor(inferred, *proto->GnParamGroup);
    if (bindings.Size() != own_params.size()) { continue; }

    // Its own signature with what it inferred bound, read where the target is.
    const auto read = [&](TypeAst const &own) { return type_resolution::ReadType(own, ExprSubst::Across(*ext_scope, bindings, func_scope)); };
    const auto assignable = [&](TypeAst const &own, TypeAst const &target) {
      return type_compare::Assignable(
        TypeRef::Of(*read(own), func_scope), TypeRef::Of(target, func_scope), func_scope, func_scope);
    };
    if (not assignable(*own_args->TypeVal, *target_args->TypeVal) or not assignable(*own_out->TypeVal, *target_out->TypeVal)) {
      continue;
    }

    // The pack takes what the parameters before it, the last, leave.
    auto pack = Opt<packs::GivenPack>();
    if (proto->FnParamGroup->GetVariadicParam() != nullptr) {
      pack = packs::GivenPack{.Open = type_compare::IsOpenTuple(given, func_scope)};
      for (auto const &arg : args | genex::views::drop(proto->FnParamGroup->Params.size() - 1)) {
        pack->Elems.emplace_back(arg.WithoutConvention().AstIn(func_scope));
      }
    }
    matches.emplace_back(proto, ext_scope, bindings, std::move(pack));
  }
  if (matches.size() < 2) { return matches; }

  // A non-generic overload wins outright: a call only binds a
  // generic from its arguments, so never one only returned.
  const auto is_generic = [](FnValueMatch const &match) {
    return genex::any_of(match.Proto->GnParamGroup->Params, [](auto const &param) { return not param->IsInherited; });
  };
  if (not genex::all_of(matches, is_generic)) { std::erase_if(matches, is_generic); }

  auto ranked = Vec<overload_resolution::RankedOverload>();
  for (auto const &match : matches) { ranked.emplace_back(RankFnValue(match, args, func_scope)); }
  auto best = Vec<FnValueMatch>();
  for (const auto i : overload_resolution::BestRanked(ranked)) { best.emplace_back(std::move(matches[i])); }
  return best;
}

auto spp::analyse::utils::fn_values::InstantiateFnValue(
  const asts::Site at, TypeRef const &value, TypeRef const &target,
  ScopeManager &sm, CompilerMetaData &meta) -> void {

  // A borrow coerced into a borrow of a "dyn" type needs the value's type's
  // copy of each of its vtable's slots.
  dyn_dispatch::RequireVtable(value, target, sm, meta);

  // A tuple or an array holds its function values element by
  // element, as "codegen::CoerceToSlot" builds them: "(f, 1)"
  // into "(FunRef[..], S32)" needs "f"'s overload for its first.
  auto const &scope = *sm.CurrentScope;
  if (value.Symbol != nullptr and target.Symbol != nullptr and value.Id != target.Id) {
    if (type_predicates::IsTypeTuple(value, scope) and type_predicates::IsTypeTuple(target, scope)) {
      const auto value_args = value.Symbol->TypeArgRefs();
      const auto target_args = target.Symbol->TypeArgRefs();
      if (value_args.size() == target_args.size()) {
        for (auto i = 0uz; i < value_args.size(); ++i) {
          InstantiateFnValue(at, value_args[i], target_args[i], sm, meta);
        }
      }
      return;
    }
    if (type_predicates::IsTypeArray(value, scope) and type_predicates::IsTypeArray(target, scope)) {
      InstantiateFnValue(at, value.Symbol->TypeArgRef("T"), target.Symbol->TypeArgRef("T"), sm, meta);
      return;
    }
  }

  const auto matches = MatchFnValue(value, target, scope);
  if (matches.size() > 1) {
    const auto protos = matches
      | genex::views::transform([](auto const &match) -> FunctionPrototypeAst const* { return match.Proto; })
      | genex::to<Vec>();
    const auto wanted = target.Symbol->FqName()->ToString();
    overload_resolution::RaiseAmbiguous(at, "function value", protos, wanted);
  }
  const auto args_id = not matches.empty() ? scopes::ArgsIdOfBindings(matches[0].Bindings, scope) : nullptr;
  if (args_id == nullptr) { return; }
  monomorphization::RequireFnInstance(
    *matches[0].Proto, *matches[0].FnScope, args_id, PackOf(matches[0]), sm, meta);
}

auto spp::analyse::utils::fn_values::FindFnValue(
  TypeRef const &value, TypeRef const &target,
  ScopeManager const &sm) -> FunctionPrototypeAst* {
  const auto matches = MatchFnValue(value, target, *sm.CurrentScope);
  if (matches.size() != 1) { return nullptr; }
  const auto args_id = scopes::ArgsIdOfBindings(matches[0].Bindings, *sm.CurrentScope);
  if (args_id == nullptr) { return matches[0].Proto; }
  return monomorphization::FindRequiredFnInstance(*matches[0].Proto, args_id, PackOf(matches[0]), *sm.CurrentScope);
}

auto spp::analyse::utils::fn_values::IsFunctor(
  TypeRef const &type, Scope const &scope) -> bool {
  // A parameter not bound yet has no class, so is called through its
  // constraint.
  if (type.Symbol == nullptr) { return false; }
  auto const &sym = *type.Symbol->AsBound();
  if (sym.Kind != TypeKind::Cls or sym.LinkedScope == nullptr or sym.IsMock()) { return false; }
  return not type_predicates::IsTypeFunction(TypeRef::ForKindCheck(sym, scope), scope)
    and marker_sups::FindFnSup(*sym.FqName(), scope).Symbol != nullptr;
}

auto spp::analyse::utils::fn_values::CallConvOf(
  TypeAst const &fn_type, Scope const &scope) -> ConventionTag {
  using asts::generate::common_types_precompiled::FUN_MUT;
  using asts::generate::common_types_precompiled::FUN_REF;
  const auto head = TypeRef::ForKindCheck(fn_type, scope);
  if (head.KindSymbol() == nullptr) { return ConventionTag::MOV; }
  if (head.IsA(*FUN_MUT, scope)) { return ConventionTag::MUT; }
  return head.IsA(*FUN_REF, scope) ? ConventionTag::REF : ConventionTag::MOV;
}

auto spp::analyse::utils::fn_values::CallMethodOf(
  const ConventionTag conv) -> Str {
  switch (conv) {
    case ConventionTag::REF: { return "call_ref"; }
    case ConventionTag::MUT: { return "call_mut"; }
    default: { return "call_mov"; }
  }
}

/// [CHECKED]
auto spp::analyse::utils::fn_values::IndirectFnTypeOf(
  ExpressionAst &expr, ScopeManager &sm,
  CompilerMetaData &meta) -> Shared<const TypeAst> {
  // Get the type of the expression, then find its functional
  // type. The functional type is the "FunRef|FunMut|FunMov" the
  // expression is or superimposes - a generic gets its one from
  // the constraints - and is null for anything not callable,
  // which the caller reports as "no valid signatures".

  // A parameter declared against a generic is called through
  // the interface its constraint promised, recorded on the
  // symbol when the instantiation was made. Read before the
  // type, which by then is whatever the generic was substituted
  // with.
  if (const auto sym = sm.CurrentScope->FindVarSymbolOutermost(expr).first;
    sym != nullptr and sym->IndirectFnType != nullptr) {
    return sym->IndirectFnType;
  }

  // Otherwise, infer the type of the expression, find its
  // functional superimpositions, and get the function type
  // on the relevant sup block.
  const auto expr_type = expr.InferType(sm, meta);
  const auto fn_sup = marker_sups::FindFnSup(*expr_type, *sm.CurrentScope);
  return fn_sup.Symbol != nullptr ? fn_sup.AstIn(*sm.CurrentScope) : nullptr;
}
