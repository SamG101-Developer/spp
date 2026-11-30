module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.dyn_dispatch;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.convention_ast;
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
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::utils::overload_resolution, MethodEntry);
use_alias(spp::asts, Ast);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::dyn_dispatch {

  /// The template "proto" was made from (through instantiations and
  /// "Self" pins), itself when it is one: what a slot is keyed by.
  static auto TemplateOf(FunctionPrototypeAst const &proto) -> FunctionPrototypeAst const*;

  namespace {
    /// A vtable "RequireVtable" made: the concrete type, and each method
    /// slot's copy.
    struct VtableRecord {
      TypeRef Concrete;
      Vec<FunctionPrototypeAst*> Slots;
    };
  }

  /// The vtables made, by the bare identities of the concrete type and the
  /// type the "dyn" type is written over.
  static auto Vtables() -> Map<TypeId, Map<TypeId, VtableRecord>>&;

  /// The upcasts analysed, by the bare identity of the type a "dyn" type is
  /// written over: the supertypes it is upcast to, in the order first seen.
  static auto Upcasts() -> Map<TypeId, Vec<TypeRef>>&;

}

auto spp::analyse::utils::dyn_dispatch::TemplateOf(FunctionPrototypeAst const &proto) -> FunctionPrototypeAst const* {
  auto const *tmpl = &proto;
  while (tmpl->GetNonGnImpl() != nullptr and tmpl->GetNonGnImpl() != tmpl) { tmpl = tmpl->GetNonGnImpl(); }
  return tmpl;
}

auto spp::analyse::utils::dyn_dispatch::Vtables() -> Map<TypeId, Map<TypeId, VtableRecord>>& {
  static auto vtables = Map<TypeId, Map<TypeId, VtableRecord>>();
  return vtables;
}

auto spp::analyse::utils::dyn_dispatch::Upcasts() -> Map<TypeId, Vec<TypeRef>>& {
  static auto upcasts = Map<TypeId, Vec<TypeRef>>();
  return upcasts;
}

auto spp::analyse::utils::dyn_dispatch::RequireVtableFor(
  TypeRef const &concrete, TypeRef const &w, ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Each slot's copy for the concrete type, made and required, so the drain gives it a body before code generation,
  // and its destructor, which the vtable's drop helper runs (nothing else names it: "drop-needs-forced-instantiation").
  const auto concrete_id = scopes::BareOf(concrete.Id);
  const auto w_id = scopes::BareOf(w.Id);
  if (not Vtables()[concrete_id].try_emplace(w_id, VtableRecord{.Concrete = concrete}).second) { return; }
  drop_utils::EnsureDropInstantiated(concrete, *sm, meta);
  auto slots = Vec<FunctionPrototypeAst*>();
  for (auto const &slot : SlotsOf(*w.Symbol)) {
    slots.push_back(overload_resolution::RequireMethodOn(slot, *concrete.Symbol, sm, meta));
  }

  // Looked up again: requiring a method can require another vtable, which may have moved the record.
  Vtables()[concrete_id][w_id].Slots = std::move(slots);

  // The vtables its upcast slots hold (a copy: requiring one can record another upcast).
  for (auto const &s_ref : UpcastsOf(w)) { RequireVtableFor(concrete, s_ref, sm, meta); }
}

auto spp::analyse::utils::dyn_dispatch::WhyNotDispatchable(
  FunctionPrototypeAst const &proto) -> Opt<Pair<Ast const*, StrView>> {
  using Reason = Pair<Ast const*, StrView>;

  // Judged on the template: an instantiation has dropped the generic parameters it was made for ("each[F=S32]").
  auto const &decl = *TemplateOf(proto);

  auto const *const self_param = decl.FnParamGroup->GetSelfParam();
  if (self_param == nullptr) { return Reason{decl.Name.get(), "has no self parameter"}; }
  if (self_param->Conv == nullptr) { return Reason{self_param, "takes self by value"}; }
  for (auto const &gn : decl.GnParamGroup->Params) {
    if (not gn->IsInherited) { return Reason{gn.get(), "has generic parameters of its own"}; }
  }
  for (auto const *param : decl.FnParamGroup->GetNonSelfParams()) {
    if (type_predicates::DoesTypeNameSelf(*param->Type)) { return Reason{param->Type.get(), "names Self in a parameter"}; }
  }
  if (type_predicates::DoesTypeNameSelf(*decl.ReturnType)) { return Reason{decl.ReturnType.get(), "returns Self"}; }
  return Nullopt;
}

auto spp::analyse::utils::dyn_dispatch::SlotsOf(
  TypeSymbol const &w) -> Vec<MethodEntry> {
  auto const &sym = *w.AsBound();
  if (sym.LinkedScope == nullptr) { return {}; }

  // Each method name, in the order the "sup" blocks declare it ("sup $name ext FunXxx", whose body is the method).
  auto names = Vec<Shared<asts::IdentifierAst>>();
  for (auto const *sup_scope : sym.LinkedScope->GetSupScopes()) {
    for (auto *const sup_ast : asts::AstBody(sup_scope->AstNode) | genex::views::cast_dynamic<SupPrototypeExtensionAst*>) {
      auto const body = asts::AstBody(sup_ast);
      auto const *const method = body.empty() ? nullptr : body[0]->To<FunctionPrototypeAst>();
      if (method == nullptr) { continue; }
      if (genex::none_of(names, [&](auto const &n) { return *n == *method->Name; })) { names.push_back(method->Name); }
    }
  }

  // Every method of each name a call on "w" can reach, overrides applied, that a slot can hold.
  auto slots = Vec<MethodEntry>();
  for (auto const &name : names) {
    for (auto const &entry : overload_resolution::MethodsOf(*sym.LinkedScope, *name)) {
      if (not WhyNotDispatchable(*entry.Proto).has_value()) { slots.push_back(entry); }
    }
  }
  return slots;
}

auto spp::analyse::utils::dyn_dispatch::SlotIndexOf(
  TypeSymbol const &w, FunctionPrototypeAst const &method) -> Opt<std::size_t> {
  // Matched by template: the call resolved to "w"'s method as a call on a "w" makes it (pinned to "w" when inherited),
  // the slot list holds the method as declared.
  auto const *const wanted = TemplateOf(method);
  const auto slots = SlotsOf(w);
  for (auto i = 0uz; i < slots.size(); ++i) {
    if (TemplateOf(*slots[i].Proto) == wanted) { return i; }
  }
  return Nullopt;
}

auto spp::analyse::utils::dyn_dispatch::SlotSignature(
  FunctionPrototypeAst const &proto) -> Str {
  // Each type by identity: an instantiation's own ("InstanceTypeId"), else as declared, read in the function's scope.
  auto const *const scope = proto.GetAstScope();
  if (scope == nullptr) { Ice("a vtable slot's function has no scope: " + proto.PrintSignature("")); }
  const auto named = [scope](scopes::TypeId id) -> Str {
    const auto ref = TypeRef::Of(id, *scope);
    if (ref.Symbol == nullptr) { return "?"; }
    const auto conv = ref.Conv == asts::ConventionTag::MUT ? "&mut " : ref.Conv == asts::ConventionTag::REF ? "&" : "";
    return conv + ref.WithoutConvention().AstIn(*scope)->ToString();
  };

  auto const *const self_param = proto.FnParamGroup->GetSelfParam();
  auto out = Str(self_param != nullptr and self_param->Conv != nullptr ? self_param->Conv->ToString() : "") + "self(";
  for (auto const *param : proto.FnParamGroup->GetNonSelfParams()) {
    out += named(param->InstanceTypeId != nullptr ? param->InstanceTypeId : scope->TypeIdOf(*param->Type)) + ", ";
  }
  out += ") -> ";
  out += named(proto.InstanceReturnTypeId != nullptr ? proto.InstanceReturnTypeId : scope->TypeIdOf(*proto.ReturnType));
  return out;
}

auto spp::analyse::utils::dyn_dispatch::DynCoercion(
  TypeRef const &value, TypeRef const &target, Scope const &scope) -> Opt<Pair<TypeRef, TypeRef>> {
  if (value.Symbol == nullptr or target.Symbol == nullptr or not type_members::AnyDynMade(scope)) { return Nullopt; }

  // A borrow of a concrete type into a borrow of a "dyn" type.
  if (value.IsBorrowed() and type_predicates::IsTypeDynBorrow(target, scope)) {
    if (type_predicates::IsTypeDyn(value, scope)) { return Nullopt; }
    return Pair<TypeRef, TypeRef>{value.WithoutConvention(), type_members::DynTargetOf(target, scope)};
  }

  // A smart pointer (by value) at a concrete type into the same one at a "dyn" type.
  const auto pointees = type_members::SmartPointees(value, target, scope);
  if (not pointees.has_value() or not type_predicates::IsTypeDyn(pointees->second, scope)
    or type_predicates::IsTypeDyn(pointees->first, scope)) { return Nullopt; }
  return Pair<TypeRef, TypeRef>{pointees->first, type_members::DynTargetOf(pointees->second, scope)};
}

auto spp::analyse::utils::dyn_dispatch::DynUpcast(
  TypeRef const &value, TypeRef const &target, Scope const &scope) -> Opt<Pair<TypeRef, TypeRef>> {
  if (value.Symbol == nullptr or target.Symbol == nullptr or not type_members::AnyDynMade(scope)) { return Nullopt; }
  const auto upcast = [&](TypeRef const &from, TypeRef const &to) -> Opt<Pair<TypeRef, TypeRef>> {
    const auto w = type_members::DynTargetOf(from, scope);
    const auto s = type_members::DynTargetOf(to, scope);
    if (w.Symbol == nullptr or s.Symbol == nullptr or scopes::BareOf(w.Id) == scopes::BareOf(s.Id)) { return Nullopt; }
    return Pair<TypeRef, TypeRef>{w, s};
  };

  // A borrow of one "dyn" type into a borrow of another.
  if (value.IsBorrowed() and target.IsBorrowed()) { return upcast(value.WithoutConvention(), target.WithoutConvention()); }

  // A smart pointer at one "dyn" type into the same one at another.
  const auto pointees = type_members::SmartPointees(value, target, scope);
  return pointees.has_value() ? upcast(pointees->first, pointees->second) : Nullopt;
}

auto spp::analyse::utils::dyn_dispatch::UpcastsOf(
  TypeRef const &w) -> Vec<TypeRef> {
  auto const &upcasts = Upcasts();
  const auto hit = upcasts.find(scopes::BareOf(w.Id));
  return hit != upcasts.end() ? hit->second : Vec<TypeRef>();
}

auto spp::analyse::utils::dyn_dispatch::UpcastSlotIndex(
  TypeRef const &w, TypeRef const &s) -> Opt<std::size_t> {
  // After the header and "w"'s method slots.
  const auto upcasts = UpcastsOf(w);
  for (auto i = 0uz; i < upcasts.size(); ++i) {
    if (scopes::BareOf(upcasts[i].Id) == scopes::BareOf(s.Id)) { return kVtableHeaderSlots + SlotsOf(*w.Symbol).size() + i; }
  }
  return Nullopt;
}

auto spp::analyse::utils::dyn_dispatch::RequireVtable(
  TypeRef const &value, TypeRef const &target, ScopeManager *sm, CompilerMetaData *meta) -> void {
  // An upcast ("dyn Label" into "dyn Widget") records the supertype among "Label"'s upcasts, and every vtable for
  // "dyn Label" made so far gains one for "dyn Widget" for its slot to hold (one made later does so itself).
  if (const auto upcast = DynUpcast(value, target, *sm->CurrentScope); upcast.has_value()) {
    auto const &[w, s] = *upcast;
    auto &targets = Upcasts()[scopes::BareOf(w.Id)];
    if (genex::any_of(targets, [&](auto const &t) { return scopes::BareOf(t.Id) == scopes::BareOf(s.Id); })) { return; }
    targets.push_back(s);
    auto made = Vec<TypeRef>();
    for (auto const &[_, by_w] : Vtables()) {
      if (const auto hit = by_w.find(scopes::BareOf(w.Id)); hit != by_w.end()) { made.push_back(hit->second.Concrete); }
    }
    for (auto const &concrete : made) { RequireVtableFor(concrete, s, sm, meta); }
    return;
  }

  // A coercion into a "dyn" type, of a concrete one.
  const auto coercion = DynCoercion(value, target, *sm->CurrentScope);
  if (not coercion.has_value()) { return; }
  auto const &[concrete, w] = *coercion;
  if (concrete.Symbol == nullptr or w.Symbol == nullptr or concrete.Symbol->AsBound()->IsGn()) { return; }
  RequireVtableFor(concrete, w, sm, meta);
}

auto spp::analyse::utils::dyn_dispatch::VtableSlots(
  TypeRef const &concrete, TypeRef const &w) -> Vec<FunctionPrototypeAst*> const* {
  auto const &vtables = Vtables();
  const auto by_concrete = vtables.find(scopes::BareOf(concrete.Id));
  if (by_concrete == vtables.end()) { return nullptr; }
  const auto hit = by_concrete->second.find(scopes::BareOf(w.Id));
  return hit != by_concrete->second.end() ? &hit->second.Slots : nullptr;
}

auto spp::analyse::utils::dyn_dispatch::ClearVtables() -> void {
  Vtables().clear();
  Upcasts().clear();
}
