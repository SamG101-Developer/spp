module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>
module spp.analyse.utils.type_members;
import spp.analyse.errors.diagnostic_sink;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.instances;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.statement_ast;
import spp.asts.sup_implementation_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ConventionAstOf);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeStructureGeneration);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ClassAttributeAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts, ClassPrototypeAst);
use_alias(spp::asts, CmpStatementAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);

namespace spp::analyse::utils::type_members {
  namespace {
    /// A type's unimplemented abstract methods, with what the answer was read off: the generation it was last known
    /// current at, and the super scopes it was gathered from.
    struct UnimplementedAbstractMethods {
      Shared<void const> Sups;
      Vec<FunctionPrototypeAst const*> Methods;
    };
  }

  static auto FindHeldByValueImpl(
    TypeRef const &ref,
    Scope const &scope,
    FuncRef<bool(TypeRef const &)> matches,
    Set<TypeSymbol const*> &seen)
    -> TypeRef;

  /** A tuple's or array's number of elements (an array's own binding of "n", however written); none if unknown. */
  static auto IndexableLen(
    TypeRef const &ref,
    Scope const &scope)
    -> Opt<std::size_t>;

  /** The type of a tuple's or array's element "index": per element for a tuple, the one "T" for an array; read off
   * the instance's identity ("TypeSymbol::TypeArgRefs"). No type past the end. */
  static auto IndexableElem(
    TypeRef const &ref,
    Scope const &scope,
    const std::size_t index)
    -> TypeRef;

  static auto _UnimplementedAbstractMethodsCache() -> Map<Scope const*, UnimplementedAbstractMethods>&;

  /// "FindDynHeldByValue"'s answer per concrete type, for the compile ("ClearCaches").
  static auto _DynHeldByValueCache() -> Map<scopes::TypeId, TypeRef>&;

  static auto SupMemberAsMethod(
    Ast const &member)
    -> FunctionPrototypeAst const*;

  /**
   * The attributes of a type and everything superimposed on it, as (owning scope, symbol) pairs. Both public
   * attribute walks go through this so that their results line up index for index, which callers rely on. They used
   * to walk separately - one over the symbol table, one over the class prototype's members, and only one of them
   * skipping generic symbols - so a single generic-typed attribute silently desynchronised them.
   * @param cls_sym The symbol of the type whose attributes are wanted.
   * @return One pair per attribute, ordered by the type itself then its super scopes, each in declaration order.
   */
  SPP_ATTR_HOT static auto CollectAttrSymbols(
    TypeSymbol const &cls_sym)
    -> Vec<Pair<Scope*, VariableSymbol*>>;

  /// A resolved type named as its symbol names it, under its
  /// convention: how a variant's members are listed.
  static auto AsType(
    TypeRef const &ref)
    -> Shared<TypeAst>;

  /// "bindings" less each binding that names one of "free": what a
  /// match against a super class binds to its free generics is no
  /// type outside its sup block.
  static auto DropFreeGnBindings(
    scopes::GenericSubst &bindings,
    Vec<std::uint64_t> const &free)
    -> void;
}

auto spp::analyse::utils::type_members::FindHeldByValueImpl(
  TypeRef const &ref,
  Scope const &scope,
  FuncRef<bool(TypeRef const &)> matches,
  Set<TypeSymbol const*> &seen)
  -> TypeRef {
  if (ref.Symbol == nullptr or ref.IsBorrowed() or ref.IsNever) { return TypeRef(); }
  auto *const sym = ref.Symbol->AsBound();
  if (sym == nullptr or sym->IsGn()) { return TypeRef(); }
  if (matches(ref)) { return ref; }
  if (not seen.insert(sym).second) { return TypeRef(); }

  // A variant's storage is raw bytes sized for its members,
  // so it is the members themselves that are held.
  if (type_predicates::IsTypeVariant(ref, scope)) {
    for (auto const &member : type_members::VariantMemberRefs(ref, scope)) {
      if (auto found = FindHeldByValueImpl(member, scope, matches, seen); found.Symbol != nullptr) { return found; }
    }
    return TypeRef();
  }

  if (sym->LinkedScope == nullptr) { return TypeRef(); }
  for (auto const &part : type_members::GetAllParts(ref, scope, true)) {
    // The part's type itself, by value: a part bound to a borrow holds the borrowed type no more than "&T" does.
    auto const &where = part.Where != nullptr ? *part.Where : scope;
    if (auto found = FindHeldByValueImpl(part.Ref.WithoutConvention(), where, matches, seen);
      found.Symbol != nullptr) {
      return found;
    }
  }
  return TypeRef();
}

auto spp::analyse::utils::type_members::FindDynHeldByValue(
  TypeRef const &ref,
  Scope const &scope)
  -> TypeRef {
  if (ref.Symbol == nullptr or ref.IsBorrowed()) { return TypeRef(); }

  // A property of the type, not of where it is asked: an instance's attributes are fixed when it is made, and a "dyn"
  // type is one by identity. It is asked at every value position, every call's parameters included, so it is
  // remembered per concrete type (an open one reads its parts through the asking scope's bindings).
  const auto id = scopes::BareOf(ref.Id);
  const auto concrete = id != nullptr and scopes::IsConcreteTypeId(id);
  auto &cache = _DynHeldByValueCache();
  if (concrete) {
    if (const auto hit = cache.find(id); hit != cache.end()) { return hit->second; }
  }
  auto found = FindHeldByValue(ref, scope, [&scope](TypeRef const &held) {
    return type_predicates::IsTypeDyn(held, scope);
  });
  if (concrete) { cache.emplace(id, found); }
  return found;
}

auto spp::analyse::utils::type_members::_DynHeldByValueCache() -> Map<scopes::TypeId, TypeRef>& {
  static auto cache = Map<scopes::TypeId, TypeRef>();
  return cache;
}

auto spp::analyse::utils::type_members::DynTargetOf(
  TypeRef const &ref,
  Scope const &scope)
  -> TypeRef {
  if (ref.Symbol == nullptr or not type_predicates::IsTypeDyn(ref, scope)) { return TypeRef(); }
  const auto args = ref.Symbol->TypeArgRefs();
  return args.empty() ? TypeRef() : args[0];
}

auto spp::analyse::utils::type_members::MemberOwnerOf(
  TypeRef const &ref,
  Scope const &scope)
  -> TypeSymbol* {
  const auto dyn_target = DynTargetOf(ref, scope);
  return dyn_target.Symbol != nullptr ? dyn_target.Symbol : ref.Symbol;
}

auto spp::analyse::utils::type_members::SmartPointees(
  TypeRef const &value,
  TypeRef const &target,
  Scope const &scope)
  -> Opt<Pair<TypeRef, TypeRef>> {
  // The template compared first: it is a pointer compare, and rules out most pairs.
  if (value.Symbol == nullptr or target.Symbol == nullptr or value.IsBorrowed() or target.IsBorrowed()) { return Nullopt; }
  if (target.Template() == nullptr or target.Template() != value.Template()) { return Nullopt; }
  if (not type_predicates::IsTypeSmartPointer(target, scope)) { return Nullopt; }
  const auto target_args = target.Symbol->TypeArgRefs();
  const auto value_args = value.Symbol->TypeArgRefs();
  if (target_args.empty() or target_args.size() != value_args.size()) { return Nullopt; }
  for (auto i = 1uz; i < target_args.size(); ++i) {
    if (target_args[i].Id != value_args[i].Id) { return Nullopt; }
  }
  return Pair<TypeRef, TypeRef>{value_args[0], target_args[0]};
}

auto spp::analyse::utils::type_members::IndexableLen(
  TypeRef const &ref,
  Scope const &scope)
  -> Opt<std::size_t> {
  if (type_predicates::IsTypeTuple(ref, scope)) { return ref.Symbol->TypeArgRefs().size(); }
  if (not type_predicates::IsTypeArray(ref, scope)) { return Nullopt; }
  const auto size = U64Of(ref.Symbol->CompArgId("n"));
  return size.has_value() ? Opt(static_cast<std::size_t>(*size)) : Nullopt;
}

auto spp::analyse::utils::type_members::IndexableElem(
  TypeRef const &ref,
  Scope const &scope,
  const std::size_t index)
  -> TypeRef {
  const auto args = ref.Symbol->TypeArgRefs();
  const auto at = type_predicates::IsTypeArray(ref, scope) ? 0uz : index;
  return at < args.size() ? args[at] : TypeRef();
}

auto spp::analyse::utils::type_members::_UnimplementedAbstractMethodsCache() -> Map<Scope const*, UnimplementedAbstractMethods>& {
  static auto cache = Map<Scope const*, UnimplementedAbstractMethods>();
  return cache;
}

auto spp::analyse::utils::type_members::SupMemberAsMethod(
  Ast const &member)
  -> FunctionPrototypeAst const* {
  if (const auto fn = member.To<FunctionPrototypeAst>(); fn != nullptr) { return fn; }
  if (const auto ext = member.To<SupPrototypeExtensionAst>(); ext != nullptr and ext->Impl != nullptr) {
    const auto final_member = ext->Impl->FinalMember();
    return final_member != nullptr ? final_member->To<FunctionPrototypeAst>() : nullptr;
  }
  return nullptr;
}

SPP_ATTR_HOT auto spp::analyse::utils::type_members::CollectAttrSymbols(
  TypeSymbol const &cls_sym)
  -> Vec<Pair<Scope*, VariableSymbol*>> {
  auto all_scopes = Vec{cls_sym.LinkedScope};
  all_scopes.append_range(cls_sym.LinkedScope->GetSupScopes());

  // Walked in the order the class declares them, each symbol found in that class's own table: the table's order is
  // incidental (re-binding a comp parameter on instantiation moves entries), and a "!conv("C")" layout and
  // "transmute" read this order.
  auto attrs = Vec<Pair<Scope*, VariableSymbol*>>{};
  for (auto *sup_scope : all_scopes) {
    const auto cls = AstAs<ClassPrototypeAst>(sup_scope->AstNode);
    if (cls == nullptr) { continue; }
    for (auto const &member : cls->Impl->Members) {
      const auto attr = member->To<ClassAttributeAst>();
      if (attr == nullptr) { continue; }
      const auto sym = sup_scope->FindVarSymbol(FromPtr(attr->Name.get()), true, false);
      if (sym == nullptr or sym->Kind != VariableKind::Attribute) { continue; }
      attrs.push_back(MakePair(sup_scope, sym));
    }
  }
  return attrs;
}

auto spp::analyse::utils::type_members::AsType(
  TypeRef const &ref)
  -> Shared<TypeAst> {
  auto name = ref.Symbol->FqName();
  return ref.Conv != ConventionTag::MOV ? name->WithConvention(ConventionAstOf(ref.Conv)) : name;
}

auto spp::analyse::utils::type_members::DropFreeGnBindings(
  scopes::GenericSubst &bindings,
  Vec<std::uint64_t> const &free)
  -> void {
  if (free.empty()) { return; }
  const auto names_free = [&](scopes::TypeIdParams const &named) {
    return named.Any([&](const std::uint64_t pid) { return genex::contains(free, pid); });
  };
  auto leaked = Vec<std::uint64_t>();
  bindings.ForEach([&](const std::uint64_t pid, const scopes::GnId value) {
    const auto &named = value.IsType() ? scopes::ParamsNamedBy(value.Type) : scopes::ParamsNamedBy(value.Comp);
    if (names_free(named)) { leaked.emplace_back(pid); }
  });
  for (const auto pid : leaked) { bindings.Erase(pid); }
}

auto spp::analyse::utils::type_members::GetAllParts(
  TypeRef const &ref,
  Scope const &scope,
  const bool collapse_arrays)
  -> Vec<TypePart> {
  auto parts = Vec<TypePart>();
  if (ref.Symbol == nullptr) { return parts; }
  const auto value = ref.WithoutConvention();

  // A tuple and an array hold their parts positionally rather
  // than as attributes, and a destructure of one records each
  // element under its index. The arguments are read off the
  // instantiation's own name, which an alias shares through
  // the scope it links to.
  if (type_predicates::IsTypeCompTimeIndexable(value, scope)) {
    // A tuple has a part per argument; an array one per element.
    auto elems = IndexableLen(value, scope).value_or(0uz);
    if (collapse_arrays and type_predicates::IsTypeArray(value, scope)) { elems = std::min(elems, 1uz); }

    for (auto i = 0uz; i < elems; ++i) {
      parts.emplace_back(MakeShared<IdentifierAst>(0uz, std::to_string(i)), i, IndexableElem(value, scope, i), &scope);
    }
    return parts;
  }

  // Everything else is its attributes, which carry the scope
  // each one's type resolves in with them.
  auto index = 0uz;
  // Named by the symbol it resolved to where one did, else from its identity: an identity naming "Self" is keyed by the
  // spelling, which would mean another type wherever the part is read.
  for (auto const &[name, attr_ref, attr_scope] : GetAllAttrs(*ref.Symbol->AsBound())) {
    parts.emplace_back(name, index++, attr_ref, attr_scope);
  }
  return parts;
}

auto spp::analyse::utils::type_members::GetAllAttrs(
  TypeSymbol const &cls_sym)
  -> Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>> {
  auto extended_syms = Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>>{};
  for (auto const &[sup_scope, sym] : CollectAttrSymbols(cls_sym)) {
    extended_syms.push_back({sym->Name, sym->TypeRefIn(*sup_scope), sup_scope});
  }

  return extended_syms;
}

auto spp::analyse::utils::type_members::CheckShadowedCmpAgreesInType(
  CmpStatementAst const &cmp_member,
  Scope &cls_scope,
  Scope const &own_scope)
  -> void {
  //
  using errors::SppSuperimpositionExtensionCmpStatementInvalidError;

  // Skip this for $Types which are mock types over functions
  // and have unique function overload covering types.
  if (cmp_member.Type.Get()->IsCompilerGeneratedType()) { return; }

  // Iterate over every scope that declares the name directly:
  // the type's scope and each of its superimpositions, which
  // is the same walk the ambiguity checks are built on.
  for (auto const &declared : member_lookup::ScopesDeclaringVar(cls_scope, *cmp_member.Name)) {
    if (declared.Where == &own_scope) { continue; }

    // A class attribute is a different member reached a different
    // way, not another declaration of this constant, and a method's
    // mock has its own overload rules.
    const auto sym = declared.Symbol;
    if (not sym->IsCompTime() or sym->Kind == VariableKind::FnMock) { continue; }

    // If the type is inconsistent with the cmp statement being
    // checked then raise an error here.
    RaiseIf<SppSuperimpositionExtensionCmpStatementInvalidError>(
      not type_compare::TypeEq(
        sym->TypeRefIn(*declared.Where), cmp_member.Type.In(own_scope),
        *declared.Where, own_scope),
      ERR_ARGS(cmp_member, *sym->Name));
  }
}

auto spp::analyse::utils::type_members::ClearCaches()
  -> void {
  _UnimplementedAbstractMethodsCache().clear();
  _DynHeldByValueCache().clear();
}

auto spp::analyse::utils::type_members::GetUnimplementedAbstractMethods(
  Scope const &type_scope)
  -> Vec<FunctionPrototypeAst const*> {
  // Every mention of a type asks this, and the answer is a property of the type rather than of the mention: it is read
  // off the methods of this scope and of the scopes above it, none of which change once the type is in place. The work
  // is a signature comparison of every abstract method against every concrete one, so recomputing it per mention is
  // what makes it one of the most expensive things in analysis.
  //
  // Keyed on the scope. The methods are the scope's own and its super scopes', which are fixed once each is made, so
  // the answer stands for as long as the super scopes do: while "GetSupScopes" hands back the same list.
  auto &cache = _UnimplementedAbstractMethodsCache();
  const auto sups = type_scope.GetSupScopes();
  const auto hit = cache.find(&type_scope);
  if (hit != cache.end() and hit->second.Sups == sups.Token()) { return hit->second.Methods; }

  // Skip on functional types because of the awkward difference with the base method having "args: Args" tuple of
  // args, and implementations having their own individual args.
  // Todo: Autopack and check?
  const auto remember = [&](Vec<FunctionPrototypeAst const*> answer) {
    cache[&type_scope] = {sups.Token(), answer};
    return answer;
  };

  if (type_scope.LinkedTypeSymbol != nullptr) {
    if (type_predicates::IsTypeFunction(TypeRef::ForKindCheck(type_scope), type_scope)) { return remember({}); }
  }

  // A method stays abstract only while nothing nearer the type implements its signature: an abstract method is
  // unimplemented when the type's method table still holds it ("overload_resolution::MethodsOf", which applies overrides
  // as a call reaching the method would), so the two never disagree. Read once per name an abstract method has.
  auto names = Vec<IdentifierAst const*>();
  for (auto const *scope : sups) {
    if (scope->AstNode == nullptr or AstAs<ClassPrototypeAst>(scope->AstNode) != nullptr) { continue; }
    for (const auto member : AstBody(FromPtr(scope->AstNode))) {
      const auto fn = SupMemberAsMethod(*member);
      if (fn == nullptr or fn->AbstractAnnotation == nullptr) { continue; }
      if (genex::none_of(names, [&](auto const *n) { return n->NameId() == fn->Name->NameId(); })) {
        names.emplace_back(fn->Name.get());
      }
    }
  }

  auto unimplemented = Vec<FunctionPrototypeAst const*>();
  for (auto const *name : names) {
    for (auto const &entry : overload_resolution::MethodsOf(type_scope, *name)) {
      if (entry.Proto->AbstractAnnotation != nullptr) { unimplemented.emplace_back(entry.Proto); }
    }
  }

  return remember(std::move(unimplemented));
}

auto spp::analyse::utils::type_members::HasBadOverride(
  Scope const &type_scope) -> bool {
  // A block's instances share its ast, which is what was checked.
  return genex::any_of(type_scope.GetSupScopes(), [](Scope const *sup_scope) {
    const auto ext = AstAs<SupPrototypeExtensionAst>(sup_scope->AstNode);
    return ext != nullptr and ext->HasBadMembers();
  });
}

auto spp::analyse::utils::type_members::AskOverrides(
  Scope const &type_scope) -> void {
  namespace sink = errors::diagnostic_sink;
  const auto tree = on_demand::TreeToAsk();
  if (not tree.has_value()) { return; }
  for (auto const *const sup_scope : type_scope.GetSupScopes()) {
    const auto ext = AstAs<SupPrototypeExtensionAst>(sup_scope->AstNode);
    if (ext == nullptr) { continue; }
    try { ext->AskMembers(ScopeManager(*tree), CompilerMetaData()); }
    catch (errors::SemanticError const &error) {
      if (not sink::IsEnabled()) { throw; }
      sink::Report(error, *ext);
    }
  }
}

auto spp::analyse::utils::type_members::AttrIndicesOf(
  Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>> const &attrs, IdentifierAst const &name)
  -> Vec<std::size_t> {
  auto out = Vec<std::size_t>();
  for (auto i = 0uz; i < attrs.size(); ++i) {
    if (*spp::get<0>(attrs[i]) == name) { out.emplace_back(i); }
  }
  return out;
}

auto spp::analyse::utils::type_members::AskFields(
  VariableSymbol const &attr) -> void {
  // An instance's copy of an attribute keeps the scope it was declared in: its
  // template's.
  const auto tree = monomorphization::TreeOnRead();
  const auto cls = tree.has_value() ? AstAs<ClassPrototypeAst>(attr.ScopeDefinedIn->AstNode) : nullptr;
  if (cls == nullptr) { return; }
  if (not cls->FieldsPart().HasBegun()) { cls->AskFields(ScopeManager(*tree), CompilerMetaData()); }
  else if (not tree->Instances.AwaitingFields.empty()) {
    monomorphization::ReadAwaitingFields(ScopeManager(*tree), [&attr](Scope const &scope) {
      return scope.FindVarSymbol(FromPtr(attr.Name.get()), true, false) == &attr;
    });
  }
}

auto spp::analyse::utils::type_members::AskHoldsNoSelf(
  TypeSymbol const &cls_sym, ScopeManager const &sm) -> void {
  if (cls_sym.LinkedScope == nullptr) { return; }
  const auto cls = AstAs<ClassPrototypeAst>(cls_sym.LinkedScope->AstNode);
  if (cls != nullptr) { cls->AskHoldsNoSelf(sm, CompilerMetaData()); }
}

auto spp::analyse::utils::type_members::AttrAstOf(
  Scope const &attr_scope, IdentifierAst const &name)
  -> ClassAttributeAst* {
  // Found by name in the class the scope is, where the symbol came from.
  for (auto const &member : attr_scope.AstNode->As<ClassPrototypeAst>()->Impl->Members) {
    if (const auto attr = member->To<ClassAttributeAst>(); attr != nullptr and *attr->Name == name) { return attr; }
  }
  return nullptr;
}

auto spp::analyse::utils::type_members::GetFieldIndexInType(
  TypeSymbol const &type_sym,
  IdentifierAst const &field_name)
  -> std::size_t {
  // A class superimposing "Gen"/"GenOnce"/a "FunXXX" gets
  // that interface's fat-pointer fields prepended ahead of
  // its own declared attributes, so an attribute's declared
  // index has to be shifted past them.
  const auto base = GetSuperimposedFatPointerFieldCount(type_sym);

  // The first attribute so named; past the last when none is (a name access to a shared one is ambiguous, so
  // the first is the one).
  const auto all_attrs = GetAllAttrs(type_sym);
  const auto indices = AttrIndicesOf(all_attrs, field_name);
  return base + (indices.empty() ? all_attrs.size() : indices.front());
}

auto spp::analyse::utils::type_members::SuperClsRefs(
  TypeRef const &ref,
  Scope const &scope)
  -> Vec<TypeRef> {
  auto out = Vec<TypeRef>();
  if (ref.Symbol == nullptr or ref.Symbol->LinkedScope == nullptr) { return out; }
  for (auto const *sup_scope : SuperClsScopes(ref.Symbol->LinkedScope->GetSupScopes())) {
    out.emplace_back(TypeRef::Of(*sup_scope->LinkedTypeSymbol, scope));
  }
  return out;
}

auto spp::analyse::utils::type_members::SuperClsScopes(
  Vec<Scope*> const &sup_scopes)
  -> Vec<Scope const*> {
  auto out = Vec<Scope const*>();
  for (auto const *sup_scope : sup_scopes) {
    if (sup_scope->LinkedTypeSymbol == nullptr
      or asts::AstAs<ClassPrototypeAst>(sup_scope->AstNode) == nullptr) { continue; }
    out.emplace_back(sup_scope);
  }
  return out;
}

auto spp::analyse::utils::type_members::SuperClsReads(
  Vec<Scope*> const &sup_scopes)
  -> Vec<Pair<TypeRef, Scope const*>> {
  auto out = Vec<Pair<TypeRef, Scope const*>>();
  for (auto const *cls_scope : SuperClsScopes(sup_scopes)) {
    out.emplace_back(TypeRef::Of(*cls_scope->LinkedTypeSymbol, *cls_scope), cls_scope);
  }
  return out;
}

auto spp::analyse::utils::type_members::UnifyInHierarchy(
  const scopes::TypeId given, Scope const &given_scope, const scopes::TypeId declared, Scope const &declared_scope,
  scopes::GenericSubst &bindings, const bool check_variant, const bool check_constraints)
  -> bool {
  if (scopes::UnifyTypeIds(given, declared, given_scope, declared_scope, bindings, check_variant, check_constraints)) {
    return true;
  }
  auto const *const given_sym = TypeRef::Of(given, given_scope).Symbol;
  if (given_sym == nullptr or given_sym->LinkedScope == nullptr) { return false; }
  // A super class's "Self" is "given": "Mk ext Tag" is "Tag[X=Mk]", as
  // "UnmetConstraint" reads it.
  const auto self = scopes::BareOf(given);
  for (auto const &[cls, cls_scope] : SuperClsReads(given_sym->LinkedScope->GetSupScopes())) {
    if (cls.Id == nullptr) { continue; }
    auto sup_bindings = scopes::GenericSubst();
    const auto cls_id = scopes::SubstituteSelfId(scopes::BareOf(cls.Id), self);
    if (scopes::UnifyTypeIds(
      cls_id, declared, *cls_scope, declared_scope, sup_bindings, check_variant, check_constraints)) {
      // "Tag[T]" against "Tag[K]" fits whatever "K" is: "T" binds it to
      // nothing.
      if (not sup_bindings.IsEmpty()) {
        DropFreeGnBindings(sup_bindings, FreeGnsOf(cls_id, *given_sym->LinkedScope));
      }
      bindings = std::move(sup_bindings);
      return true;
    }
    // Todo (open-bugs.md #68): one side is solved at a time, so a match
    // needing both ("Pair[S32, T]" against "Pair[K, U64]") fits neither.
    if (scopes::ParamsNamedBy(cls_id).IsEmpty()) { continue; }
    if (UnifySuperClsFreeGns(
      cls_id, *cls_scope, FreeGnsOf(cls_id, *given_sym->LinkedScope), declared, declared_scope, check_variant,
      check_constraints)) {
      bindings = scopes::GenericSubst();
      return true;
    }
  }
  return false;
}

auto spp::analyse::utils::type_members::FreeGnsOf(
  const scopes::TypeId cls, Scope const &type_scope)
  -> Vec<std::uint64_t> {
  // A sup block's parameters its head does not name are bound only
  // through its super class ("sup_blocks::CallBoundParamsOf").
  auto free = Vec<std::uint64_t>();
  if (cls == nullptr) { return free; }
  auto const &named = scopes::ParamsNamedBy(cls);
  if (named.IsEmpty()) { return free; }
  for (auto const *const block : type_scope.GetSupScopes()) {
    if (not sup_blocks::IsSupBlock(FromPtr(block->AstNode))) { continue; }
    for (const auto pid : sup_blocks::CallBoundParamsOf(*block)) {
      if (named.Has(pid) and not genex::contains(free, pid)) { free.emplace_back(pid); }
    }
  }
  return free;
}

auto spp::analyse::utils::type_members::UnifySuperClsFreeGns(
  const scopes::TypeId cls, Scope const &cls_scope, Vec<std::uint64_t> const &free, const scopes::TypeId wanted,
  Scope const &wanted_scope, const bool check_variant, const bool check_constraints)
  -> bool {
  // Solved from "wanted", the class read as a pattern: "Tag[U64]" is an
  // instance of "Tag[T]" with "T = U64", if "U64" meets "T"'s constraints.
  if (free.empty() or wanted == nullptr) { return false; }
  auto solved = scopes::GenericSubst();
  if (not scopes::UnifyTypeIds(wanted, cls, wanted_scope, cls_scope, solved, check_variant, check_constraints)) {
    return false;
  }

  // Only a free generic may be solved: any other is fixed, so it fits
  // only itself.
  auto fixed_rebound = false;
  solved.ForEach([&](const std::uint64_t pid, const scopes::GnId value) {
    if (genex::contains(free, pid)) { return; }
    const auto itself = value.IsType()
      ? value.Type == scopes::ParamTypeId(pid)
      : value.Comp == scopes::ParamCompId(pid);
    fixed_rebound = fixed_rebound or not itself;
  });
  return not fixed_rebound;
}

auto spp::analyse::utils::type_members::FatPointerWidthOf(
  TypeRef const &ref, Scope const &scope)
  -> std::size_t {
  // "Gen"/"GenOnce" lower to a single opaque llvm coroutine handle
  // (the "llvm.coro.begin" result) rather than a true 2-pointer fat
  // pointer - only the "FunXXX" family is a { fn_ptr, env_ptr } pair.
  if (type_predicates::IsTypeGenerator(ref, scope)) { return 1uz; }
  if (type_predicates::IsTypeFunction(ref, scope)) { return 2uz; }
  return 0uz;
}

auto spp::analyse::utils::type_members::GetSuperimposedFatPointerFieldCount(
  TypeSymbol const &type_sym)
  -> std::size_t {
  // The first "Fun*"/"Gen*" type superimposed decides it.
  if (type_sym.LinkedScope == nullptr) { return 0uz; }
  auto const &scope = *type_sym.LinkedScope;
  for (auto const &sup : SuperClsRefs(TypeRef::ForKindCheck(type_sym, scope), scope)) {
    if (const auto width = FatPointerWidthOf(sup, scope); width > 0) { return width; }
  }
  return 0uz;
}

auto spp::analyse::utils::type_members::FindHeldByValue(
  TypeRef const &ref,
  Scope const &scope,
  FuncRef<bool(TypeRef const &)> matches)
  -> TypeRef {
  auto seen = Set<TypeSymbol const*>();
  return FindHeldByValueImpl(ref, scope, matches, seen);
}

auto spp::analyse::utils::type_members::FindRecursiveAttrType(
  ClassPrototypeAst const &type,
  ScopeManager const &sm)
  -> Shared<TypeAst> {
  // A type holding itself by value, directly or through anything
  // held by value - another class's attribute, a tuple, an array, a
  // variant or a generic class ("Wrap[Self]"), or its own generic
  // ("A[T]" inside "A") - is infinitely large. The attribute's
  // source type is returned, as this is used for error reporting
  // exclusively.
  auto const &scope = *sm.CurrentScope;
  auto const *const self_template = TypeRef::ForKindCheck(*type.GetClsSymbol(), scope).Template();
  const auto is_self = [&](TypeRef const &held) { return held.Template() == self_template; };
  for (auto const *attr : type.Impl->Members
       | genex::views::ptr
       | genex::views::cast_dynamic<ClassAttributeAst*>) {
    if (FindHeldByValue(attr->Type.In(scope), scope, is_self).Symbol != nullptr) {
      return attr->Type.Written;
    }
  }
  return nullptr;
}

auto spp::analyse::utils::type_members::IndexBoundOf(
  TypeRef const &ref,
  Scope const &scope)
  -> std::size_t {
  // A tuple's bound is its number of arguments; an array's is its
  // compile-time "n", always known once resolved.
  // Todo: What about variadic tuples? Per-proto analysis catches this?
  //  Add some unit tests to check.
  if (const auto elems = IndexableLen(ref, scope); elems.has_value()) { return *elems; }

  // The caller has already checked the kind, so anything else
  // is a compiler bug.
  constexpr auto err_msg = "Non indexable type used in index check";
  Ice(*ref.Symbol->FqName(), scope, err_msg);
}

auto spp::analyse::utils::type_members::GetNthTypeOfIndexableType(
  const std::size_t index,
  TypeRef const &ref,
  Scope const &scope)
  -> TypeRef {
  if (type_predicates::IsTypeCompTimeIndexable(ref, scope)) {
    return IndexableElem(ref, scope, index);
  }

  // The caller has already checked the kind, so anything else
  // is a compiler bug.
  constexpr auto err_msg = "Non indexable type used in index check";
  Ice(*ref.Symbol->FqName(), scope, err_msg);
}

/// [CHECKED]
auto spp::analyse::utils::type_members::VariantMembers(
  TypeAst const &type, Scope const &scope) -> Vec<Shared<TypeAst>> {
  // Read off its identity, which alone orders the members.
  return VariantMemberRefs(TypeRef::Of(type, scope), scope)
    | genex::views::transform([](auto const &x) { return AsType(x); })
    | genex::to<Vec>();
}

/// [CHECKED]
auto spp::analyse::utils::type_members::VariantMemberStep(
  TypeRef const &member) -> spp::utils::InternedId {
  return spp::utils::Intern("<" + member.Symbol->AsBound()->FqName()->ToString() + ">");
}

auto spp::analyse::utils::type_members::VariantMemberAt(
  TypeRef const &ref, const spp::utils::InternedId step, Scope const &scope) -> Opt<TypeRef> {
  for (auto const &member : VariantMemberRefs(ref, scope)) {
    if (member.Symbol != nullptr and VariantMemberStep(member) == step) { return member; }
  }
  return Nullopt;
}

auto spp::analyse::utils::type_members::VariantMemberRefs(
  TypeRef const &ref, Scope const &scope) -> Vec<TypeRef> {
  // Never types won't have variant members so guard against
  // that at the start.
  const auto sym = ref.IsNever ? nullptr : ref.Symbol;
  if (sym == nullptr) { return {}; }

  // Its identity lists its members, flattened and in order,
  // each what it means; anything else is not a variant.
  if (ref.Id == nullptr or not scopes::HeaderOf(ref.Id).IsVariant) { return {}; }
  auto members = Vec<TypeRef>();
  // Read straight off each member's identity, one per member:
  // a member's index is its tag.
  for (const auto member : scopes::HeaderOf(ref.Id).VariantMembers) { members.emplace_back(TypeRef::Of(member, scope)); }
  return members;
}
