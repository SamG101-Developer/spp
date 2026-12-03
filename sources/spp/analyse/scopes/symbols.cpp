module;
#include <spp/macros.hpp>

module spp.analyse.scopes.symbols;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.substitution;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_ast;
import spp.asts.type_postfix_expression_operator_nested_type_ast;
import spp.asts.type_statement_ast;
import spp.asts.type_unary_expression_ast;
import spp.asts.type_unary_expression_operator_namespace_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.mixins.visibility_enabled_ast;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_sym_info;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeIdArg);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, AnnotationAst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ClassPrototypeAst);
use_alias(spp::asts, CmpStatementAst);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionMutAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, SupPrototypeFunctionsAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts, TypePostfixExpressionAst);
use_alias(spp::asts, TypePostfixExpressionOperatorNestedTypeAst);
use_alias(spp::asts, TypeStatementAst);
use_alias(spp::asts, TypeUnaryExpressionAst);
use_alias(spp::asts, TypeUnaryExpressionOperatorNamespaceAst);
use_alias(spp::asts::mixins, VisibilityAst);
use_alias(spp::asts::utils, Visibility);
use_alias(spp::codegen, LlvmTypeSymbolInfo);

namespace spp::analyse::scopes {
  using spp::analyse::scopes::Scope;
  using spp::analyse::scopes::TypeSymbol;

  /// The aliases a chain of them has passed through, to stop on
  /// one it comes back to. Inline: a chain is short.
  template <typename S = TypeSymbol>
  using PassedAliases = spp::SmallVec<S const*, 4>;

  namespace {
    /// The variadic packs given a parameter identity ("GnPackParamId"): by pack, and each identity's name.
    struct GnPackParams {
      spp::Map<void const*, std::uint64_t> Ids;
      spp::Map<std::uint64_t, spp::Str> Names;
    };
  }

  static auto NextTypeSymbolSerial() -> std::uint64_t;

  /// The one place reading a type makes an instantiation: what "id" (already read where "scope" reads it) names,
  /// made there. Each reader decides when it may make.
  static auto MakeOnRead(
    Scope const &scope, TypeId id) -> TypeSymbol*;

  /// Whether "id" is "!" ("Never"), by the identity "Never" is stamped with.
  static auto IsNeverId(TypeId id) -> bool;

  /// "id" read where "scope" reads it: as it is in its own symbol's ("owner") scope, else through the scope's bindings.
  static auto ReadIdIn(
    TypeSymbol const *owner, TypeId id, Scope const &scope) -> TypeId;

  /// An instantiation's argument for its template's parameter "name" ("TypeSymbol::TypeArgRef",
  /// "TypeSymbol::CompArgId"): the name is read against the template's own parameters, once, and the argument found by
  /// that parameter's identity ("FindArgOf"). A variadic parameter finds nothing: its elements are positional, and no
  /// one argument is its value. The kind is as found, so a caller reads the field it wants, and gets null from a name
  /// of the other kind (each parameter's name has one kind).
  static auto IdArgNamed(
    TypeSymbol const &inst, spp::Str const &name) -> spp::Opt<TypeIdArg>;

  /// What a written type names here ("Scope::FindTypeSymbol");
  /// else, for a name written as an open instantiation not
  /// made from here yet, the one its arguments name here,
  /// made now ("MakeOnRead").
  static auto FindOrMakeTypeSymbol(
    Scope const &scope, TypeAst const &type) -> TypeSymbol*;

  /// Whether a marker annotation was written on this type, or
  /// on the template it substitutes. An instantiation is built
  /// fresh rather than copied from its template, so "!thread_hazard"
  /// on "Rc" only reaches "Rc[S32]" along the "DerivesFromSymbol"
  /// chain - the same route "IsZeroType" takes.
  static auto DirectThreadMarker(
    TypeSymbol const *sym, bool TypeSymbol::*flag) -> bool;

  /// Whether a generic parameter was declared as "T: ThreadSafe"
  /// constrained, which is the only thing that can make an
  /// unbound generic safe.
  static auto HasThreadSafeConstraint(
    TypeSymbol const &sym) -> bool;

  static auto IsThreadSafeRec(
    TypeSymbol const *sym,
    spp::Set<TypeSymbol const*> &seen)
    -> bool;

  /// Whether "sym" is one of the compiler's own kinds in "known", by its class: an instantiation shares its template's
  /// class, and a user's own type of the same name is not one.
  static auto IsCompilerKind(
    TypeSymbol const &sym,
    spp::Vec<spp::Shared<spp::asts::TypeAst>> const &known)
    -> bool;

  /// Whether "visit" answers true for any type a value of "sym" holds directly: the arguments of a compiler-lowered
  /// type (tuple, variant, array, pointer, generator, future), then each attribute's type. Stops at the first.
  static auto AnyHeldType(
    TypeSymbol const &sym,
    spp::FuncRef<bool(TypeSymbol const*)> visit)
    -> bool;

  static auto CanHoldBorrowsRec(
    TypeSymbol const *sym,
    spp::Set<TypeSymbol const*> &seen)
    -> bool;

  static auto GnTypeParams() -> spp::Map<std::uint64_t, spp::analyse::scopes::TypeSymbol*>&;

  static auto GnCompParams() -> spp::Map<std::uint64_t, spp::analyse::scopes::VariableSymbol*>&;

  static auto GnPacks() -> GnPackParams&;

  template <typename S>
  static auto WasPassed(PassedAliases<S> const &passed, S const *const sym) -> bool;
}

auto spp::analyse::scopes::NextTypeSymbolSerial() -> std::uint64_t {
  static auto serial = static_cast<std::uint64_t>(0);
  return ++serial;
}

auto spp::analyse::scopes::ReadIdIn(
  TypeSymbol const *owner, const TypeId id, Scope const &scope) -> TypeId {
  return owner != nullptr and owner->LinkedScope == &scope ? id : scope.ReadIn(id);
}

auto spp::analyse::scopes::MakeOnRead(
  Scope const &scope, const TypeId id) -> TypeSymbol* {
  return id != nullptr ? spp::analyse::utils::monomorphization::InstantiateForScope(id, scope) : nullptr;
}

auto spp::analyse::scopes::IsNeverId(
  const TypeId id) -> bool {
  using spp::asts::generate::common_types_precompiled::NEVER;
  // Stamped on its last part ("Never" of "std::never::Never"), as every precompiled type is.
  auto const *const part = NEVER != nullptr ? NEVER->LastTypePart() : nullptr;
  return id != nullptr and part != nullptr and part->StampedTypeId() != nullptr
    and BareOf(id) == BareOf(part->StampedTypeId());
}

auto spp::analyse::scopes::IdArgNamed(
  TypeSymbol const &inst, spp::Str const &name) -> spp::Opt<TypeIdArg> {
  using namespace spp::analyse::scopes;
  if (inst.Id == nullptr or inst.LinkedScope == nullptr or HeaderOf(inst.Id).Kind != TypeKey::Tag::Inst) {
    return spp::Nullopt;
  }
  auto const *const tmpl = HeaderOf(inst.Id).Symbol();
  auto const *const params = tmpl != nullptr ? tmpl->GnParams() : nullptr;
  if (params == nullptr) { return spp::Nullopt; }
  for (auto const &param : params->Params) {
    if (param->Name->ToString() == name and param->ParamId() != 0) {
      return FindArgOf(HeaderOf(inst.Id).Args, param->ParamId());
    }
  }
  return spp::Nullopt;
}

auto spp::analyse::scopes::FindOrMakeTypeSymbol(
  Scope const &scope, TypeAst const &type) -> TypeSymbol* {
  // Find the type symbol. If there is type symbol for the type name, then
  // return it.
  if (const auto sym = scope.FindTypeSymbol(&type); sym != nullptr) {
    return sym;
  }

  // The open instantiation the type was stamped with, read raw from its
  // template's instances (not re-read through this scope's bindings, which is
  // what found nothing); the stamps are read in the order "FindTypeSymbol"
  // reads them. Make the instantiation its identity names here.
  const auto last = type.LastTypePart();
  auto open = scope.FindTypeSymbolById(type.StampedTypeId());
  if (open == nullptr and last != &type) { open = scope.FindTypeSymbolById(last->StampedTypeId()); }
  if (open != nullptr) {
    // An open instantiation of a class or an alias.
    const auto makes = open->InstanceOf != nullptr and (open->Kind == TypeKind::Cls or open->Alias != nullptr);
    return makes ? MakeOnRead(scope, scope.ReadIn(open->Id)) : nullptr;
  }

  // Stamped before a part of it could be read ("A[Self::n]"
  // stamped while "Self::n" was still the member, keyed now
  // as "A[4_uz]"), the stamp names nothing, and not what the
  // type keys to now: that instantiation is made, from its
  // template. A stamp that reads as the same identity is an
  // instantiation not made yet, left to whoever makes it.
  using namespace spp::analyse::scopes;
  const auto id = scope.TypeIdOf(type);
  if (not IsClosedTypeId(id) or HeaderOf(id).Kind != TypeKey::Tag::Inst) { return nullptr; }
  const auto stamp = last->StampedTypeId();
  if (stamp == nullptr or scope.ReadIn(stamp) == id) { return nullptr; }
  auto const *const tmpl = HeaderOf(id).Symbol();
  if (tmpl == nullptr or tmpl->Kind != TypeKind::Cls) { return nullptr; }
  return MakeOnRead(scope, id);
}

auto spp::analyse::scopes::DirectThreadMarker(
  TypeSymbol const *sym, bool TypeSymbol::*flag) -> bool {
  // Look at a symbol and move through its derivations to check
  // the "flag", such as thread safety etc.
  for (auto const *s = sym; s != nullptr; s = s->DerivesFromSymbol.get()) {
    if (s->*flag) { return true; }
  }
  return false;
}

auto spp::analyse::scopes::HasThreadSafeConstraint(
  TypeSymbol const &sym) -> bool {
  using spp::asts::generate::common_types_precompiled::THREAD_SAFE;

  const auto scope = sym.ScopeDefinedIn != nullptr
    ? sym.ScopeDefinedIn
    : sym.LinkedScope;
  if (scope == nullptr) { return false; }

  // A constraint naming the special "ThreadSafe" type (or an
  // alias of it), as the template it stands for.
  return genex::any_of(sym.TypeConstraints, [&](auto const &c) {
    const auto head = TypeRef::ForKindCheck(*c, *scope);
    return head.KindSymbol() != nullptr and head.IsA(*THREAD_SAFE, *scope);
  });
}

auto spp::analyse::scopes::IsThreadSafeRec(
  TypeSymbol const *sym,
  spp::Set<TypeSymbol const*> &seen)
  -> bool {
  using spp::analyse::utils::type_members::GetAllAttrs;
  using namespace spp::asts::generate::common_types_precompiled;

  // A symbol that could not be resolved is not evidence
  // of a hazard. A type reached twice ie via a cycle,
  // adds nothing the first visit did not already account for.
  if (sym == nullptr) { return true; }
  if (not seen.insert(sym).second) { return true; }

  // A hazard stays one however it is wrapped.
  if (DirectThreadMarker(sym, &TypeSymbol::IsDirectlyThreadHazard)) {
    return false;
  }

  // A "dyn" type's value is of some type the program does not know here, which may be a hazard, so it is never safe,
  // nor is anything holding one ("Arc[dyn W]"). Opting in would be a "dyn W and ThreadSafe" (multiple bounds, deferred).
  if (IsCompilerKind(*sym, {DYN})) { return false; }

  // A generic bound to a real type answers with whatever it
  // was bound to; an unbound one is safe only where it was
  // constrained to be, because nothing else stops it being
  // instantiated with a hazard.
  if (sym->IsGn()) {
    const auto bound = sym->LinkedSymbol();
    if (bound != sym and not bound->IsGn()) { return IsThreadSafeRec(bound, seen); }
    const auto ok = HasThreadSafeConstraint(*sym);
    return ok;
  }

  // Unsafe if anything it holds is.
  return not AnyHeldType(*sym, [&](TypeSymbol const *held) { return not IsThreadSafeRec(held, seen); });
}

auto spp::analyse::scopes::IsCompilerKind(
  TypeSymbol const &sym,
  spp::Vec<spp::Shared<spp::asts::TypeAst>> const &known)
  -> bool {
  // Looked up through the symbol's own scope ("LinkedScope", which lives as long as it), not where it was first
  // written, which can be a discarded generic body.
  const auto scope = sym.LinkedScope;
  if (sym.Name == nullptr or scope == nullptr or sym.Type == nullptr) { return false; }
  return genex::any_of(known, [&](auto const &kind) {
    const auto kind_sym = scope->FindTypeSymbol(kind.get());
    return kind_sym != nullptr and kind_sym->Type == sym.Type;
  });
}

auto spp::analyse::scopes::AnyHeldType(
  TypeSymbol const &sym,
  spp::FuncRef<bool(TypeSymbol const*)> visit)
  -> bool {
  using spp::analyse::utils::type_members::GetAllAttrs;
  using namespace spp::asts::generate::common_types_precompiled;

  // Some types hold their values without attributes, lowered straight to LLVM (a "NonNull" owning a "T"): what they
  // hold is their arguments, as the identity holds them (the name spells them as written where it was made, which
  // they need not mean here).
  if (IsCompilerKind(sym, {TUP, VAR, ARR, NON_NULL, GEN, GEN_ONCE, FUT}) and sym.Id != nullptr) {
    auto const &head = HeaderOf(sym.Id);
    auto arg_ids = spp::Vec<TypeId>();
    if (head.IsVariant) { arg_ids.append_range(head.VariantMembers); }
    else if (head.Kind == TypeKey::Tag::Inst) {
      for (auto const &arg : ArgsOf(head.Args)) { if (arg.TypeVal != nullptr) { arg_ids.emplace_back(arg.TypeVal); } }
    }
    for (const auto arg_id : arg_ids) {
      if (visit(sym.LinkedScope->FindTypeSymbolById(arg_id))) { return true; }
    }
  }

  // Every other type holds its attributes.
  if (sym.LinkedScope != nullptr and sym.Type != nullptr) {
    for (auto const &attr : GetAllAttrs(sym)) {
      if (visit(spp::get<1>(attr).Symbol)) { return true; }
    }
  }
  return false;
}

auto spp::analyse::scopes::CanHoldBorrowsRec(
  TypeSymbol const *sym,
  spp::Set<TypeSymbol const*> &seen)
  -> bool {
  using namespace spp::asts::generate::common_types_precompiled;

  // An unresolved type could be anything. A type reached twice (a cycle) adds nothing to its first visit.
  if (sym == nullptr) { return true; }
  if (not seen.insert(sym).second) { return false; }

  // Borrows are second class: only a closure's environment (any function value, a "$" mock included), a coroutine's
  // frame or a future can carry one.
  if (sym->IsMock() or IsCompilerKind(*sym, {FUN_MOV, FUN_MUT, FUN_REF, GEN, GEN_ONCE, FUT})) { return true; }

  // A bound generic answers as what it is bound to; an unbound one could be a closure.
  if (sym->IsGn()) {
    const auto bound = sym->LinkedSymbol();
    if (bound != sym and not bound->IsGn()) { return CanHoldBorrowsRec(bound, seen); }
    return true;
  }

  return AnyHeldType(*sym, [&](TypeSymbol const *held) { return CanHoldBorrowsRec(held, seen); });
}

auto spp::analyse::scopes::GnTypeParams() -> spp::Map<std::uint64_t, spp::analyse::scopes::TypeSymbol*>& {
  static auto params = spp::Map<std::uint64_t, spp::analyse::scopes::TypeSymbol*>();
  return params;
}

auto spp::analyse::scopes::GnCompParams() -> spp::Map<std::uint64_t, spp::analyse::scopes::VariableSymbol*>& {
  static auto params = spp::Map<std::uint64_t, spp::analyse::scopes::VariableSymbol*>();
  return params;
}

auto spp::analyse::scopes::GnPacks() -> GnPackParams& {
  static auto packs = GnPackParams();
  return packs;
}

template <typename S>
auto spp::analyse::scopes::WasPassed(PassedAliases<S> const &passed, S const *const sym) -> bool {
  for (auto i = 0uz; i < passed.size(); ++i) {
    if (passed[i] == sym) { return true; }
  }
  return false;
}

SPP_MOD_BEGIN
spp::analyse::scopes::Symbol::~Symbol() = default;

spp::analyse::scopes::NamespaceSymbol::NamespaceSymbol(
  Shared<IdentifierAst> name,
  Scope *scope) :
  Name(std::move(name)),
  LinkedScope(scope) {
}

spp::analyse::scopes::NamespaceSymbol::NamespaceSymbol(
  NamespaceSymbol const &that) :
  Name(that.Name),
  LinkedScope(that.LinkedScope),
  Owner(that.Owner),
  Declares(that.Declares),
  IsFfiPackage(that.IsFfiPackage) {
}

spp::analyse::scopes::NamespaceSymbol::~NamespaceSymbol() = default;

auto spp::analyse::scopes::NamespaceSymbol::NeedsDeepCopy() const -> bool {
  // Nothing about a namespace is per-instantiation.
  return false;
}

auto spp::analyse::scopes::NamespaceSymbol::operator==(
  NamespaceSymbol const &that) const -> bool {
  // Equality done by pointer.
  return this == &that;
}

spp::analyse::scopes::VariableSymbol::VariableSymbol(
  Shared<IdentifierAst> name,
  Shared<TypeAst> type,
  Scope *ScopeDefinedIn,
  const VariableKind kind,
  const bool is_mutable,
  const asts::utils::Visibility visibility) :
  Name(std::move(name)),
  Type(std::move(type)),
  ScopeDefinedIn(ScopeDefinedIn),
  Kind(kind),
  IsMutable(is_mutable),
  VisibilityFallback(visibility),
  MemInfo(MakeUnique<utils::memory_state::MemoryInfo>()) {
  LlvmInfo = MakeShared<codegen::LlvmVarSymbolInfo>();
  CompTimeValue = nullptr;
}

spp::analyse::scopes::VariableSymbol::VariableSymbol(
  VariableSymbol const &that) :
  Name(AstCloneShared(that.Name)),
  Type(that.Type),
  ScopeDefinedIn(that.ScopeDefinedIn),
  Kind(that.Kind),
  OwnParamId(that.OwnParamId),
  BindsParamId(that.BindsParamId),
  IsVariadic(that.IsVariadic),
  Pack(that.Pack),
  CompConstraints(that.CompConstraints),
  IsMutable(that.IsMutable),
  AliasSymbol(that.AliasSymbol),
  ViewRoot(that.ViewRoot),
  ViewSteps(that.ViewSteps),
  IndirectFnType(that.IndirectFnType),
  VisibilityFallback(that.VisibilityFallback),
  VisibilityFrom(that.VisibilityFrom),
  MemInfo(that.MemInfo->Clone()),
  LlvmInfo(MakeShared<codegen::LlvmVarSymbolInfo>()),
  CompTimeValue(AstClone(that.CompTimeValue)),
  BoundCompId(that.BoundCompId) {
  LlvmInfo->Alloca = that.LlvmInfo->Alloca;
  LlvmInfo->ValueType = that.LlvmInfo->ValueType;
}

spp::analyse::scopes::VariableSymbol::~VariableSymbol() = default;

auto spp::analyse::scopes::RegisterGnTypeParam(TypeSymbol &param) -> void {
  GnTypeParams()[param.OwnParamId] = &param;
}

auto spp::analyse::scopes::FindGnTypeParamById(const std::uint64_t id) -> TypeSymbol* {
  const auto hit = GnTypeParams().find(id);
  return hit != GnTypeParams().end() ? hit->second : nullptr;
}

auto spp::analyse::scopes::RegisterGnCompParam(VariableSymbol &param) -> void {
  GnCompParams()[param.OwnParamId] = &param;
}

auto spp::analyse::scopes::FindGnCompParamById(const std::uint64_t id) -> VariableSymbol* {
  const auto hit = GnCompParams().find(id);
  return hit != GnCompParams().end() ? hit->second : nullptr;
}

auto spp::analyse::scopes::ClearGnParams() -> void {
  GnTypeParams().clear();
  GnCompParams().clear();
  GnPacks().Ids.clear();
  GnPacks().Names.clear();
}

auto spp::analyse::scopes::GnPackParamId(
  void const *pack, Str const &name) -> std::uint64_t {
  // Minted the first time a pack is asked for, and the same identity every time after.
  auto &packs = GnPacks();
  if (const auto hit = packs.Ids.find(pack); hit != packs.Ids.end()) { return hit->second; }
  const auto id = NextGnParamId();
  packs.Ids.emplace(pack, id);
  packs.Names.emplace(id, name);
  return id;
}

auto spp::analyse::scopes::ArgNameOf(
  TypeIdArg const &arg) -> Str {
  SPP_ASSERT(arg.Named);
  return ParamNameOf(arg.Slot);
}

auto spp::analyse::scopes::ParamNameOf(
  const std::uint64_t id) -> Str {
  // "Self" is parameter 0; otherwise whichever registry holds the identity.
  if (id == 0) { return "Self"; }
  if (auto const *const type = FindGnTypeParamById(id); type != nullptr) { return Str(type->Name->ToView()); }
  if (auto const *const comp = FindGnCompParamById(id); comp != nullptr) { return comp->Name->Val; }
  const auto hit = GnPacks().Names.find(id);
  return hit != GnPacks().Names.end() ? hit->second : Str();
}

auto spp::analyse::scopes::NameTypeIdOf(
  TypeSymbol const &sym)
  -> TypeId {
  if (const auto param = sym.ParamId(); param != 0) { return ParamTypeId(param); }
  if (sym.Kind == TypeKind::Self) { return ParamTypeId(0); }
  if (sym.InstanceOf != nullptr and sym.Id != nullptr) { return sym.Id; }
  auto key = TypeKey();
  key.PushSymbol(&sym);
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::NextGnParamId() -> std::uint64_t {
  // Never zero, which is what a symbol that is not a parameter
  // holds.
  static auto next = static_cast<std::uint64_t>(0);
  return ++next;
}

auto spp::analyse::scopes::VariableSymbol::NeedsDeepCopy() const -> bool {
  // The memory state and the alloca belong to one instantiation.
  return true;
}

auto spp::analyse::scopes::VariableSymbol::operator==(
  VariableSymbol const &that) const -> bool {
  return this == &that;
}

auto spp::analyse::scopes::TypeSymbol::IsCopyable() const -> bool {
  auto settled = true;
  return _IsCopyable(settled);
}

auto spp::analyse::scopes::TypeSymbol::_IsCopyable(bool &settled) const -> bool {
  // If this is a generic type, then check the copyable
  // flag on this type, and the bound type.
  if (IsGn()) {
    if (const auto bound = AsBound(); bound != this) {
      settled = false;
      return IsDirectlyCopyable or bound->_IsCopyable(settled);
    }
  }

  // An instantiation (one of a generic class's): its "Copy" may
  // hold only for some arguments. Asked tens of thousands of times
  // by the memory analysis, so a settled answer is kept while its
  // inputs stand.
  if (InstanceOf != nullptr and LinkedScope != nullptr) {
    Vec<Scope*> const &sups = LinkedScope->GetSupScopes();
    if (CopyableCache.has_value() and CopyableCache->Over == LinkedScope and CopyableCache->Sups == sups) {
      return CopyableCache->Copyable;
    }
    auto own_settled = LinkedScope->SupsAttached;
    const auto copyable = [&] {
      for (auto const *sup_scope : sups) {
        if (sup_scope->LinkedTypeSymbol == nullptr) { continue; }
        if (not utils::marker_sups::IsCopyMarker(TypeRef::ForKindCheck(*sup_scope), *sup_scope)) { continue; }

        // "Copy" superimposed over a generic class ("sup [T] P[T]
        // ext Copy") only holds for an instance whose attributes
        // are all copyable: copying "P[Str]" would copy the "Str",
        // which is then destroyed twice. Such an instance moves.
        return genex::all_of(utils::type_members::GetAllAttrs(*this), [&own_settled](auto const &attr) {
          auto const *const attr_sym = get<1>(attr).Symbol;
          return attr_sym == nullptr or attr_sym->_IsCopyable(own_settled);
        });
      }
      return false;
    }();
    if (own_settled) { CopyableCache = CopyableAnswer{.Over = LinkedScope, .Sups = sups, .Copyable = copyable}; }
    settled = settled and own_settled;
    return copyable;
  }

  // Use the normal test of if this symbol is directly
  // copyable, or if the symbol being derived from is
  // directly copyable.
  return IsDirectlyCopyable
    or (DerivesFromSymbol != nullptr and DerivesFromSymbol->_IsCopyable(settled));
}

auto spp::analyse::scopes::TypeSymbol::IsZeroType() const -> bool {
  return IsDirectlyZeroType
    or (DerivesFromSymbol != nullptr and DerivesFromSymbol->IsZeroType());
}

auto spp::analyse::scopes::TypeSymbol::IsMustUse() const -> bool {
  return IsDirectlyMustUse
    or (DerivesFromSymbol != nullptr and DerivesFromSymbol->IsMustUse());
}

auto spp::analyse::scopes::TypeSymbol::IsGn() const -> bool {
  return Kind == TypeKind::GnTypeParam or Kind == TypeKind::GnTypeArg;
}

auto spp::analyse::scopes::TypeSymbol::IsMock() const -> bool {
  return Kind == TypeKind::FnMock or Kind == TypeKind::ClosureMock;
}

auto spp::analyse::scopes::TypeSymbol::IsImport() const -> bool {
  return Alias != nullptr and Alias->IsFromUseStmt;
}

auto spp::analyse::scopes::TypeSymbol::IsSelf() const -> bool {
  return Kind == TypeKind::Self or (Kind == TypeKind::GnTypeArg and Name->IsSelfType());
}

auto spp::analyse::scopes::TypeSymbol::IsBareTemplate() const -> bool {
  return Kind == TypeKind::Cls and InstanceOf == nullptr and Alias == nullptr and Type != nullptr
    and not Type->GnParamGroup->Params.empty();
}

auto spp::analyse::scopes::TypeSymbol::IsThreadSafe() const -> bool {
  // Only ever asked where a "ThreadSafe" constraint was
  // actually written, so the walk is not memoised: it runs
  // a handful of times per program rather than once per
  // type comparison.
  auto seen = Set<TypeSymbol const*>();
  return IsThreadSafeRec(this, seen);
}

auto spp::analyse::scopes::TypeSymbol::CanHoldBorrows() const -> bool {
  auto seen = Set<TypeSymbol const*>();
  return CanHoldBorrowsRec(this, seen);
}

auto spp::analyse::scopes::VariableSymbol::IsGn() const -> bool {
  return Kind == VariableKind::GnCompParam or Kind == VariableKind::GnCompArg;
}

auto spp::analyse::scopes::VariableSymbol::IsBorrow() const -> bool {
  return (MemInfo != nullptr and MemInfo->AstBorrowed != nullptr) or (Type != nullptr and Type->GetConvention() != nullptr);
}

auto spp::analyse::scopes::VariableSymbol::IsCompTime() const -> bool {
  // Everything with no runtime storage of its own: a "cmp"
  // constant, a function's mock constant, and a comp generic.
  return Kind == VariableKind::Constant or Kind == VariableKind::FnMock or IsGn();
}

auto spp::analyse::scopes::VariableSymbol::IsImport() const -> bool {
  // Before stage 3 an import is marked by its kind; after, by the
  // target it found (and it takes that target's kind).
  return Kind == VariableKind::Import or AliasSymbol != nullptr;
}

auto spp::analyse::scopes::VariableSymbol::BoundCompVal() const -> ExpressionAst* {
  // Only a comp generic carries a binding, and only once an
  // argument has been given for it.
  if (Kind != VariableKind::GnCompArg or CompTimeValue == nullptr) { return nullptr; }
  return CompTimeValue->To<ExpressionAst>();
}

auto spp::analyse::scopes::VariableSymbol::AsBound() const -> VariableSymbol const* {
  // The chain was followed where the argument was written ("BoundCompId"): a parameter at its end is that parameter.
  if (BoundCompId != nullptr and BoundCompId->Kind == CompKey::Part::Param) {
    if (auto const *const param = FindGnCompParamById(BoundCompId->ParamId); param != nullptr) { return param; }
  }
  return this;
}

auto spp::analyse::scopes::VariableSymbol::FqName() const -> Shared<ExpressionAst> {
  if (IsGn()) { return Name; }

  // Fully qualify the name from the root scope.
  auto qualifier_scope = ScopeDefinedIn;
  auto scopes = Vec<Scope*>();

  while (qualifier_scope->Parent != nullptr) {
    while (holds_alternative<ScopeBlockName>(qualifier_scope->Name)) {
      qualifier_scope = qualifier_scope->Parent;
    }
    scopes.emplace_back(qualifier_scope);
    qualifier_scope = qualifier_scope->Parent;
  }

  auto qualified_name = Unique<ExpressionAst>(nullptr);
  qualified_name = AstClone(get<ScopeIdentifierName>(scopes.back()->Name).Name);
  for (auto qualifier_scope : scopes | genex::views::reverse | genex::views::drop(1)) {
    const auto raw_ns_name = get<ScopeIdentifierName>(qualifier_scope->Name).Name.get();
    auto ns_name = MakeShared<IdentifierAst>(raw_ns_name->PosStart(), raw_ns_name->Val);
    auto ns_op = MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(nullptr, std::move(ns_name));
    qualified_name = MakeUnique<PostfixExpressionAst>(std::move(qualified_name), std::move(ns_op));
    qualifier_scope = qualifier_scope->Parent;
  }

  auto ns_op = MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(nullptr, AstCloneShared(Name));
  qualified_name = MakeUnique<PostfixExpressionAst>(std::move(qualified_name), std::move(ns_op));

  // Return the qualified expression (either IdentifierAst or
  // PostfixExpressionAst)
  return qualified_name;
}

spp::analyse::scopes::TypeSymbol::TypeSymbol(
  Shared<TypeIdentifierAst> name,
  ClassPrototypeAst *type,
  Scope *scope,
  Scope *scope_defined_in,
  const TypeKind kind,
  const bool is_directly_copyable,
  const asts::utils::Visibility visibility,
  const ConventionTag convention,
  Vec<Shared<TypeAst>> const &generic_constraints) :
  Name(std::move(name)),
  Type(type),
  LinkedScope(scope),
  ScopeDefinedIn(scope_defined_in),
  Kind(kind),
  TypeConstraints(generic_constraints),
  VisibilityFallback(visibility),
  Convention(convention),
  LlvmInfo(MakeShared<codegen::LlvmTypeSymbolInfo>()),
  IsDirectlyCopyable(is_directly_copyable),
  IsDirectlyZeroType(false),
  Serial(NextTypeSymbolSerial()) {
}

spp::analyse::scopes::TypeSymbol::TypeSymbol(TypeSymbol const &that) :
  Name(that.Name),
  Type(that.Type),
  LinkedScope(that.LinkedScope),
  ScopeDefinedIn(that.ScopeDefinedIn),
  Kind(that.Kind),
  IsVariadic(that.IsVariadic),
  OwnParamId(that.OwnParamId),
  BindsParamId(that.BindsParamId),
  InstanceOf(that.InstanceOf),
  Id(that.Id),
  TypeConstraints(that.TypeConstraints),
  BoundTypeVal(that.BoundTypeVal),
  BoundPack(that.BoundPack),
  DerivesFromSymbol(that.DerivesFromSymbol),
  VisibilityFallback(that.VisibilityFallback),
  VisibilityFrom(that.VisibilityFrom),
  Convention(that.Convention),
  IsDirectlyCopyable(that.IsDirectlyCopyable),
  IsDirectlyZeroType(that.IsDirectlyZeroType),
  IsDirectlyMustUse(that.IsDirectlyMustUse),
  IsDirectlyThreadHazard(that.IsDirectlyThreadHazard),
  DeclaredAbi(that.DeclaredAbi),
  Serial(NextTypeSymbolSerial()) {
  // Shared rather than cloned: an alias's description is
  // fixed once resolved, and an instantiation of a generic
  // alias builds its own ("FindOrMakeClsInstance") rather
  // than mutating one it was handed.
  Alias = that.Alias;
  LlvmInfo = that.LlvmInfo;
}

spp::analyse::scopes::TypeSymbol::~TypeSymbol() = default;

auto spp::analyse::scopes::TypeSymbol::NeedsDeepCopy() const -> bool {
  // An alias is rewritten per instantiation, and a method's "$" mock is the instantiation's own: its function type is
  // read with the block's bindings ("Box[S32]::$get" is a "FunRef[(&Box[S32],), S32]"), so it is not the template's.
  return Alias != nullptr or Kind == TypeKind::FnMock;
}

auto spp::analyse::scopes::TypeSymbol::operator==(
  TypeSymbol const &that) const -> bool {
  return this == &that;
}

auto spp::analyse::scopes::TypeSymbol::GnParams() const -> GenericParameterGroupAst* {
  if (Alias != nullptr) { return Alias->Params.get(); }
  return Type != nullptr ? Type->GnParamGroup.get() : nullptr;
}

auto spp::analyse::scopes::TypeSymbol::LinkedSymbol() const -> TypeSymbol* {
  // Borrowed: owned by the scope it links, which outlives any caller.
  return LinkedScope != nullptr and LinkedScope->LinkedTypeSymbol != nullptr
    ? LinkedScope->LinkedTypeSymbol.get()
    : const_cast<TypeSymbol*>(this);
}

auto spp::analyse::scopes::TypeSymbol::LinkTo(
  TypeSymbol const &target) -> void {
  Type = target.Type;
  LinkedScope = target.LinkedScope;
  DerivesFromSymbol = const_cast<TypeSymbol&>(target).SharedFromThis<TypeSymbol>();
  LlvmInfo = target.LlvmInfo;
  InvalidateFqNameCache();
}

auto spp::analyse::scopes::TypeSymbol::BindTo(
  TypeSymbol const &target) -> void {
  Type = target.Type;
  LinkedScope = target.LinkedScope;
  IsDirectlyCopyable = target.IsDirectlyCopyable;
  IsDirectlyZeroType = target.IsDirectlyZeroType;
  IsDirectlyMustUse = target.IsDirectlyMustUse;
  DeclaredAbi = target.DeclaredAbi;
  TypeConstraints = target.TypeConstraints;
}

auto spp::analyse::scopes::TypeSymbol::AsBound() const -> TypeSymbol* {
  // Followed link by link until a symbol links to itself, or the walk comes back round ("Self" stand-ins can name each
  // other). The loop is found by Brent's method: a marker left at each power of two, met again only on a loop, so each
  // link is followed once, and nothing is allocated.
  auto *s = const_cast<TypeSymbol*>(this);
  auto *marker = s;
  auto power = 1uz;
  auto steps = 0uz;
  while (s->IsGn() or s->IsSelf()) {
    auto *const linked = s->LinkedSymbol();
    if (linked == s or linked == marker) { break; }
    s = linked;
    if (++steps == power) {
      marker = s;
      power *= 2;
      steps = 0;
    }
  }
  return s;
}

auto spp::analyse::scopes::AliasInfo::DeclaredIn() const -> Scope* {
  if (WrittenIn == nullptr) { Ice("alias has no scope it was written in"); }
  return WrittenIn->AstNode != nullptr and WrittenIn->AstNode == Stmt ? WrittenIn->Parent : WrittenIn;
}

auto spp::analyse::scopes::VariableSymbol::UseTarget() const -> VariableSymbol* {
  // A cycle of "use"s is rejected where one is declared, but can be followed before then.
  auto *s = const_cast<VariableSymbol*>(this);
  auto passed = PassedAliases<VariableSymbol>{s};
  while (s->AliasSymbol != nullptr
    and not WasPassed(passed, static_cast<VariableSymbol const*>(s->AliasSymbol.get()))) {
    s = s->AliasSymbol.get();
    passed.emplace_back(s);
  }
  return s;
}

auto spp::analyse::scopes::TypeSymbol::AliasTarget(
  Scope const &scope, const bool make) const -> TypeSymbol* {
  // Followed until nothing changes, or until it comes back to an alias it has passed: a cycle ("type A = B",
  // "type B = A") is rejected where it is declared ("aliases::StatementTarget"), but can be followed before then (the
  // borrow check of a target, earlier in the same stage). Read where it was written first: its linked scope is the
  // target class's own, where the target's spelling can name that class's parameters instead ("type Mine = Vec[A]" in
  // "sup A", read in "Vec", is "Vec[A=A]").
  const auto read = [make](Scope const *where, TypeAst const &resolved) -> TypeSymbol* {
    if (where == nullptr) { return nullptr; }
    return make ? FindOrMakeTypeSymbol(*where, resolved) : where->FindTypeSymbol(&resolved);
  };
  auto *s = const_cast<TypeSymbol*>(this);
  auto passed = PassedAliases<>{s};
  while (s->Alias != nullptr and s->Alias->Resolved != nullptr) {
    auto const &resolved = *s->Alias->Resolved;
    auto *next = read(s->Alias->WrittenIn, resolved);
    if (next == nullptr) { next = read(s->LinkedScope, resolved); }
    if (next == nullptr) { next = read(&scope, resolved); }
    if (next == nullptr or WasPassed(passed, next)) { break; }
    passed.emplace_back(next);
    s = next;
  }
  return s;
}

auto spp::analyse::scopes::TypeSymbol::AliasTargetId(
  const TypeId args) const -> TypeId {
  if (Alias == nullptr or Alias->Resolved == nullptr) { return nullptr; }
  auto const &resolved = *Alias->Resolved;
  auto const *const where = Alias->WrittenIn;
  // Its stamp, unless that still has an unresolved part (stamped before "Buf::n" could be read): then keyed again.
  auto target = resolved.LastTypePart()->StampedTypeId();
  if ((target == nullptr or target->HasUnresolved) and where != nullptr) { target = where->TypeIdOf(resolved); }
  if (target == nullptr or args == nullptr or Alias->Params == nullptr) { return target; }

  // The alias's own parameters bound to the arguments; an enclosing block's, which the target can name too, are left.
  // Qualified: GCC ICEs ("lookup_mark") on the unqualified lookup from this member.
  const auto params = spp::analyse::scopes::ParamsDeclaredBy(*Alias->Params);
  return SubstituteTypeId(target, spp::analyse::scopes::BindingsOfArgs(args, &params));
}

auto spp::analyse::scopes::TypeSymbol::UseTarget() const -> TypeSymbol* {
  // Followed as "AliasTarget" is, stopping on an alias it has passed: a cycle
  // of "use"s is rejected where one is declared, but can be followed before
  // then.
  auto s = const_cast<TypeSymbol*>(this);
  auto passed = PassedAliases<>{s};
  while (s->Alias != nullptr
    and s->Alias->IsFromUseStmt
    and s->Alias->WrittenIn != nullptr
    and s->Alias->Written != nullptr) {
    auto *const next = s->Alias->WrittenIn->FindHeadSymbol(*s->Alias->Written);
    if (next == nullptr or WasPassed(passed, next)) { break; }
    passed.emplace_back(next);
    s = next;
  }
  return s;
}

auto spp::analyse::scopes::TypeSymbol::InstanceTemplate() const -> TypeSymbol* {
  auto *const target = UseTarget();
  return target->Alias == nullptr ? target : const_cast<TypeSymbol*>(this);
}

auto spp::analyse::scopes::TypeSymbol::FqName(
  const bool ignore_dollar) const -> Shared<TypeAst> {
  // An alias is transparent, so it answers with the type it
  // resolves to rather than with its own name.
  if (Alias != nullptr) {
    return Alias->Resolved;
  }

  // A parameter answers with a name of its own, recording
  // it, so a use of it is looked up by identity, rather than
  // by spelling. Not "Name" itself: that node is shared with
  // the arguments made from the parameter and with every
  // binding made from those, so an identity recorded on it would follow
  // them everywhere.
  if (Kind == TypeKind::GnTypeParam and OwnParamId != 0) {
    if (_CachedFqName == nullptr) {
      _CachedFqName = AstCloneShared(Name);
      _CachedFqName->StampTypeId(spp::analyse::scopes::NameTypeIdOf(*this));
    }
    return _CachedFqName;
  }

  // A binding answers with what it is bound to: the parameter
  // it passes along, or the type it was given. Its own name
  // is only its spelling, which means something else wherever
  // it is read. A binding with no scope to reach records the
  // argument it was given instead.
  if (Kind == TypeKind::GnTypeArg and LinkedSymbol() != this) {
    auto bound = LinkedSymbol()->FqName();
    return Convention != ConventionTag::MOV
      ? bound->WithConvention(spp::analyse::scopes::ConventionAstOf(Convention))
      : bound;
  }
  if (Kind == TypeKind::GnTypeArg and BoundTypeVal != nullptr) {
    return BoundTypeVal;
  }

  // If the type is generic (an unbound binding), or is "Self",
  // return the name as-is.
  if (IsGn() or LinkedScope == nullptr or IsSelf()) {
    return Name;
  }

  if (IsMock()
    and (ignore_dollar or LinkedScope->Parent != LinkedScope->GetParentModule())) {
    // A method's mock is declared in its "sup" block, so it
    // is named through the type that block is over:
    // "main::A::$Method". A closure's mock, and a declaration
    // site, keep the bare name.
    const auto sup_node = LinkedScope->Parent->AstNode;
    const auto in_sup_block = asts::AstAs<SupPrototypeFunctionsAst>(sup_node) != nullptr
      or asts::AstAs<SupPrototypeExtensionAst>(sup_node) != nullptr;
    if (ignore_dollar or not in_sup_block or Kind == TypeKind::ClosureMock) { return Name; }

    // A generic owner ("sup [T] A[T]", or "sup Str" over a
    // defaulted "Str[A]") keeps the bare name.
    const auto owner_name = AstName(sup_node);
    const auto owner_gn = owner_name->LastTypePart()->GnArgGroup.get();
    if (owner_gn != nullptr and not owner_gn->Args.empty()) { return Name; }
    const auto owner_sym = LinkedScope->Parent->FindHeadSymbol(*owner_name);
    if (owner_sym == nullptr or owner_sym == this or owner_sym->IsGn()
      or owner_sym->IsMock()
      or (owner_sym->Type != nullptr and not owner_sym->Type->GnParamGroup->Params.empty())) { return Name; }
    // Built from copies: the owner's name is its shared cached
    // one, and analysing this type would mark that as analysed
    // for every other use of it (skipping, say, its abstract-type
    // check).
    return MakeShared<TypePostfixExpressionAst>(
      AstCloneShared(owner_sym->FqName()),
      MakeShared<TypePostfixExpressionOperatorNestedTypeAst>(nullptr, AstCloneShared(Name)));
  }

  // Everything above returns a name that already exists. What
  // is left builds one, walking the scopes above the linked
  // scope and minting an ast node per namespace part, so it
  // is worth not doing twice: the walk reads only the shape of
  // the scope tree, which is fixed until a scope is re-parented.
  if (_CachedFqNameGen == ScopeLinkageGeneration()) {
    return _CachedFqName;
  }

  // Fully qualify the name from the root scope. A class's name
  // records its identity on its last part (below), so it is
  // built from a copy: "Name" is shared with the declaration.
  const auto records_id = Kind == TypeKind::Cls and Alias == nullptr;
  auto qualifier_scope = LinkedScope->Parent;
  auto qualified_name = records_id ? AstCloneShared(Name) : shared_cast<TypeAst>(Name);
  while (qualifier_scope->Parent != nullptr) {
    while (holds_alternative<ScopeBlockName>(qualifier_scope->Name)) {
      qualifier_scope = qualifier_scope->Parent;
    }
    const auto raw_ns_name = get<ScopeIdentifierName>(qualifier_scope->Name).Name.get();
    auto ns_name = MakeShared<IdentifierAst>(raw_ns_name->PosStart(), raw_ns_name->Val);
    auto ns_op = MakeShared<TypeUnaryExpressionOperatorNamespaceAst>(std::move(ns_name), nullptr);
    qualified_name = MakeShared<TypeUnaryExpressionAst>(std::move(ns_op), std::move(qualified_name));
    qualifier_scope = qualifier_scope->Parent;
  }

  // Re-add the convention of the type if it exists.
  _CachedFqName = Convention != ConventionTag::MOV
    ? qualified_name->WithConvention(spp::analyse::scopes::ConventionAstOf(Convention))
    : qualified_name;
  _CachedFqNameGen = ScopeLinkageGeneration();

  // A class's name records its identity. A closed one means it
  // from anywhere; an open instantiation's arguments are read
  // again from the scope asking ("Scope::FindBoundTypeSymbolById"),
  // through that scope's bindings of the generics they name. It
  // is on the last part, where every stamp is read from (as
  // "type_resolution::StampTypeParts" records them), and on the
  // whole name too, which "Scope::FindTypeSymbol" reads first.
  // A bare template is not a type yet, so records nothing: its
  // arguments are filled in where the name is analysed (as
  // "type_resolution::StampType" leaves it).
  if (records_id and not IsBareTemplate()) {
    const auto id = spp::analyse::scopes::NameTypeIdOf(*this);
    _CachedFqName->StampTypeId(id);
    _CachedFqName->LastTypePart()->StampTypeId(id);
  }
  return _CachedFqName;
}

auto spp::analyse::scopes::TypeSymbol::CompArgId(
  Str const &name) const -> CompId {
  // Off the identity, as "TypeArgRef".
  auto const &inst = *LinkedSymbol();
  const auto id_arg = IdArgNamed(inst, name);
  return id_arg.has_value() ? id_arg->CompVal : nullptr;
}

auto spp::analyse::scopes::TypeSymbol::TypeArgRef(
  Str const &name) const -> TypeRef {
  // Get the linked symbol and create the empty type arg
  // list.
  auto const &inst = *LinkedSymbol();
  const auto id_arg = IdArgNamed(inst, name);
  return id_arg.has_value() and id_arg->TypeVal != nullptr
    ? TypeRef::Of(id_arg->TypeVal, *inst.LinkedScope)
    : TypeRef();
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::TypeArgRefs() const -> Vec<TypeRef> {
  // Get the linked symbol and create the empty type arg
  // list.
  auto const &inst = *LinkedSymbol();
  auto types = Vec<TypeRef>();

  // If the instantiation is not a type key "Inst" tag
  // type, then return the empty type list.
  if (inst.Id == nullptr or inst.LinkedScope == nullptr or HeaderOf(inst.Id).Kind != TypeKey::Tag::Inst) {
    return types;
  }

  // Otherwise, extract the args off of the head (all by
  // identity), and keep the type args only, as refs: a type
  // pack's list as its elements ("Tup[S32, Bool]" is "S32",
  // "Bool").
  for (auto const &arg : ArgsOf(HeaderOf(inst.Id).Args)) {
    if (arg.TypeVal == nullptr) { continue; }
    if (not IsPackTypeId(arg.TypeVal)) {
      types.emplace_back(TypeRef::Of(arg.TypeVal, *inst.LinkedScope));
      continue;
    }
    for (const auto elem : HeaderOf(arg.TypeVal).PackElements) { types.emplace_back(TypeRef::Of(elem, *inst.LinkedScope)); }
  }
  return types;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::GnSelfName() const -> Shared<TypeAst> {
  // This effectively takes a symbol like "Vec" (a template),
  // and create "Vec[T=T]" from it, when it is a template with
  // generics ("IsBareTemplate"; see the "Vec" example).
  auto fq = FqName();
  if (IsBareTemplate()) {
    // Attach the generics.
    return fq->WithGns(
      GenericArgumentGroupAst::FromParams(*Type->GnParamGroup));
  }
  return fq;
}

auto spp::analyse::scopes::TypeSymbol::GnSelfId() const -> TypeId {
  // An instantiation is the identity it is filed under (not an alias's, whose name keys as its target); anything
  // else is keyed once it keys resolved.
  if (InstanceOf != nullptr and Alias == nullptr and Id != nullptr) { return Id; }
  if (_GnSelfId != nullptr) { return _GnSelfId; }
  if (ScopeDefinedIn == nullptr) { return nullptr; }
  const auto id = ScopeDefinedIn->TypeIdOf(*GnSelfName());
  const auto out = id != nullptr ? id : ScopeDefinedIn->TypeIdOfSymbol(*this);
  if (out != nullptr and not out->HasUnresolved) { _GnSelfId = out; }
  return out;
}

/// [CHECKED]
spp::analyse::scopes::TypeRef::TypeRef(
  TypeSymbol *resolved,
  const TypeId id,
  const ConventionTag conv,
  const bool never) :
  Symbol(resolved),
  Conv(conv),
  IsNever(never),
  Id(resolved != nullptr ? BareOf(id) : nullptr) {
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::FromId(
  Scope const &scope, const TypeId id, TypeSymbol *open, const ConventionTag conv,
  const bool never, const OnMissing missing) -> TypeRef {
  // Find the type symbol by its id (as long as it doesn't
  // contain "Self"). Make the symbol if it's missing and
  // the flag allows creation.
  auto sym = id != nullptr and not id->HasSelf ? scope.FindTypeSymbolById(id) : nullptr;
  if (missing == OnMissing::Make and sym == nullptr and id != nullptr
    and not id->HasSelf and open != nullptr and open->Alias == nullptr and open->InstanceOf != nullptr
    and open->Kind == TypeKind::Cls and HeaderOf(id).IsInstance()) {
    ignore = MakeOnRead(scope, id);
    sym = scope.FindTypeSymbolById(id);
  }

  // Build the type ref from the symbol and the carried
  // flags.
  return TypeRef(
    sym != nullptr ? sym : missing == OnMissing::Null ? nullptr : open,
    id, conv, never);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Of(
  TypeAst const &type, Scope const &scope) -> TypeRef {
  // Keyed first: an instance filed under the identity is the answer, held with the identity's convention (a generic
  // argument's identity carries its binding's, "Scope::KeyBinding"). Only a type not filed yet is looked up by spelling
  // and made.
  if (const auto id = scope.TypeIdOf(type); id != nullptr and not id->HasSelf) {
    if (auto *const sym = scope.FindTypeSymbolById(id); sym != nullptr) {
      return TypeRef(sym, id, static_cast<ConventionTag>(HeaderOf(id).Conv), type.IsNeverType());
    }
  }

  // Find the symbol if it exists in the provided scope, otherwise create it.
  const auto found = FindOrMakeTypeSymbol(scope, type);
  if (found == nullptr) { return TypeRef(); }

  // Build the type ref from the newly created "found",
  // which is a found or monomorphised
  return FromId(
    scope, scope.TypeIdOf(type), found->AliasTarget(scope),
    found->HeldConvention(&type), type.IsNeverType());
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Of(
  TypeSymbol &sym, Scope const &scope,
  const Opt<ConventionTag> conv,
  const OnMissing missing) -> TypeRef {
  // Get the id of the type symbol, and get the "bare" id
  // version of it.
  const auto id = ReadIdIn(&sym, BareOf(scope.TypeIdOfSymbol(sym)), scope);

  // Move through the alias if there is one, via the alias
  // target in the scope, then call the "FromId" function
  // too.
  const auto open = sym.Alias != nullptr ? sym.AliasTarget(scope) : &sym;
  return FromId(
    scope, id, open, conv.value_or(id != nullptr ? static_cast<ConventionTag>(HeaderOf(id).Conv) : sym.HeldConvention()),
    sym.Name != nullptr and sym.Name->IsNeverType(), missing);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Of(
  const TypeId id, Scope const &scope,
  const Opt<ConventionTag> conv,
  const Opt<bool> never) -> TypeRef {
  // An identity carries its convention, and "!" is the
  // "Never" class by identity. This is the main function
  // to create a type ref.
  const auto own_conv = id != nullptr
    ? static_cast<ConventionTag>(HeaderOf(id).Conv)
    : ConventionTag::MOV;

  // Call into the "FromId" function with the "null" flag
  // for a non-existing symbol; this is purely an accessor.
  auto ref = FromId(
    scope, id, nullptr, conv.value_or(own_conv),
    never.value_or(false), OnMissing::Null);

  // Unless given, "!" is read off the identity ("IsNeverId").
  if (not never.has_value()) {
    ref.IsNever = ref.Symbol != nullptr and IsNeverId(id);
  }
  return ref;
}

auto spp::analyse::scopes::TypeRef::FindOrMake(
  const TypeId id, Scope const &scope) -> TypeRef {
  // An identity read to be used is an instantiation point, as a written type is ("FindOrMakeTypeSymbol"): what is
  // filed under it, else made. One holding "Self" is what it names where "Self" is bound (never made from here), and a
  // template over its own parameters ("GnSelfId") is the template.
  auto ref = Of(id, scope);
  if (ref.Symbol != nullptr or id == nullptr) { return ref; }
  auto const &head = HeaderOf(id);
  auto *found = id->HasSelf ? scope.FindTypeSymbolById(id) : nullptr;
  if (found == nullptr and head.IsInstance() and head.Symbol() != nullptr and head.Symbol()->GnSelfId() == BareOf(id)) {
    found = head.Symbol();
  }
  if (found == nullptr and not id->HasSelf and head.IsInstance()) {
    found = MakeOnRead(scope, id);
  }
  return found != nullptr ? TypeRef(found, id, ref.Conv, ref.IsNever) : ref;
}

auto spp::analyse::scopes::TypeRef::ForKindCheck(
  TypeSymbol const &sym, Scope const &scope) -> TypeRef {
  // "Template" reads only the identity and the symbol, so the instantiation filed under it is not looked up.
  const auto id = ReadIdIn(&sym, BareOf(scope.TypeIdOfSymbol(sym)), scope);
  const auto open = sym.Alias != nullptr
    ? sym.AliasTarget(scope, false)
    : const_cast<TypeSymbol*>(&sym);
  return TypeRef(open, id, ConventionTag::MOV, false);
}

auto spp::analyse::scopes::TypeRef::ForKindCheck(
  TypeAst const &type, Scope const &scope) -> TypeRef {
  // Held as written: a borrow or "!" stays one, so the same checks reject it.
  const auto head = type.IsNeverType() ? nullptr : scope.FindHeadSymbol(type);
  if (head == nullptr) { return TypeRef(); }
  auto ref = ForKindCheck(*head, scope);
  if (type.GetConvention() != nullptr) { ref.Conv = type.GetConvention()->Tag(); }
  return ref;
}

auto spp::analyse::scopes::TypeRef::ForKindCheck(
  Scope const &scope) -> TypeRef {
  return ForKindCheck(*scope.LinkedTypeSymbol, scope);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::ReadIn(
  Scope const &scope, const OnMissing missing) const -> TypeRef {
  // Read a type ref into another scope, using the scope's
  // bindings to canon it. Skip a canon if not required.
  if (Id == nullptr) { return *this; }
  const auto id = ReadIdIn(Symbol, Id, scope);

  // Use the new id to build a type ref from the "FromId"
  // method.
  return FromId(
    scope, id, Symbol, Conv, IsNever, missing);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Substitute(
  GenericSubst const &subst, Scope const &scope,
  const OnMissing missing) const -> TypeRef {
  // Substitute the type by its id and substitution pack,
  // and send in all the current info (symbol, conv, never
  // flag etc).
  if (Id == nullptr) { return *this; }
  return FromId(
    scope, SubstituteTypeId(Id, subst), Symbol, Conv,
    IsNever, missing);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Template() const -> TypeSymbol* {
  // Get the head of the symbol, and if it is an instance,
  // return the symbol on the head. If the head's kind is
  // a symbol, set the tracking symbol to it. Importantly,
  // it is not an instantiation (concrete like S32, or
  // template like Vec).
  // A class's instance names its template directly, as its identity's head does.
  if (Symbol != nullptr and Symbol->InstanceOf != nullptr and Symbol->Kind == TypeKind::Cls and Symbol->Alias == nullptr) {
    return Symbol->InstanceOf;
  }
  auto named = Symbol;
  if (Id != nullptr) {
    auto const &head = HeaderOf(Id);
    if (head.IsInstance()) { return head.Symbol(); }
    if (head.Kind == TypeKey::Tag::Symbol and head.Symbol() != nullptr) { named = head.Symbol(); }
  }
  if (named == nullptr) { return nullptr; }

  // Get the bound version of the symbol through its linked
  // scope, and get the bound symbol's "template" if it has
  // one, otherwise it itself is the template, so return it.
  const auto bound = named->AsBound();
  return bound->InstanceOf != nullptr ? bound->InstanceOf : bound;
}

/// [CHECKED]
auto spp::analyse::scopes::ConventionAstOf(
  const ConventionTag tag) -> Unique<ConventionAst> {
  // The convention ast for the tag; nothing for "MOV".
  if (tag == ConventionTag::MUT) { return MakeUnique<ConventionMutAst>(nullptr, nullptr); }
  if (tag == ConventionTag::REF) { return MakeUnique<ConventionRefAst>(nullptr); }
  return nullptr;
}

auto spp::analyse::scopes::PrecompiledTemplate(
  TypeAst const &tmpl, Scope const &scope) -> TypeSymbol* {
  // Extract from the cache if its available and return the
  // value. If not, The cache will be updated at the end of
  // the function.
  auto &cache = asts::generate::common_types_precompiled::TEMPLATE_SYMBOLS;
  if (const auto hit = cache.find(&tmpl); hit != cache.end()) { return hit->second.second; }

  // Find the template symbol from the scope, and map through
  // its alias target if it has one. Nullptr guard for safety.
  auto sym = scope.FindTypeSymbol(&tmpl);
  if (sym == nullptr) { return nullptr; }
  // Nothing is made: this backs "TypeRef::IsA", which kind
  // checks call while the "sup" scopes attach.
  sym = sym->AliasTarget(scope, false);

  // If this symbol contains a template (ie isn't a template
  // itself), then move into the template.
  if (sym->InstanceOf != nullptr) { sym = sym->InstanceOf; }

  // Update the cache so next time it comes directly out of
  // the cache map. Return the symbol.
  if (auto held = static_shared_cast<TypeAst const>(
    tmpl.weak_from_this().lock()); held != nullptr) {
    cache.emplace(&tmpl, MakePair(std::move(held), sym));
  }
  return sym;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::IsA(
  TypeAst const &tmpl, Scope const &scope) const -> bool {
  // Get the template symbol for this type ref, and check by
  // pointer against the precompiled template for the type
  // passed in.
  const auto mine = Template();
  return mine != nullptr and mine == spp::analyse::scopes::PrecompiledTemplate(
    tmpl, scope);
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::SameAs(
  TypeRef const &that) const -> bool {
  // Two type refs are the same if their ids are the same,
  // and their conventions are the same too.
  return Id != nullptr and Id == that.Id and Conv == that.Conv;
}

auto spp::analyse::scopes::TypeRef::IsCopy() const -> bool {
  return Symbol != nullptr and not IsBorrowed() and Symbol->IsCopyable();
}

auto spp::analyse::scopes::TypeRef::IsMoveOnly() const -> bool {
  return Symbol != nullptr and not IsNever and not IsBorrowed() and not Symbol->IsCopyable();
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::AstIn(
  Scope const &scope) const -> Shared<TypeAst> {
  // Get the type ast from either the symbols fq name (should
  // the symbol exist), and otherwise the scope's "type ast of"
  // for the id.
  if (Id == nullptr) { return nullptr; }
  auto type = Symbol != nullptr
    ? AstCloneShared(Symbol->FqName())
    : scope.TypeAstOf(Id);
  if (type == nullptr or Conv == ConventionTag::MOV) { return type; }

  // Given a convention is now guaranteed, build the convention
  // ast and add it into the type.
  return type->WithConvention(spp::analyse::scopes::ConventionAstOf(Conv));
}

auto spp::analyse::scopes::TypeRef::ViewIn(
  Scope const &scope) const -> Shared<TypeAst> {
  if (Id != nullptr and Symbol != nullptr and Conv == ConventionTag::MOV) { return Symbol->FqName(); }
  return AstIn(scope);
}

/// [CHECKED]
auto spp::analyse::scopes::VariableSymbol::TypeRefIn(
  Scope const &scope) const -> TypeRef {
  // Take the current type and re-create it in the provided
  // scope. Null guard (should never be hit).
  return Type != nullptr ? TypeRef::Of(*Type, scope) : TypeRef{};
}

auto spp::analyse::scopes::TypeSymbol::HeldConvention(
  TypeAst const *written) const -> ConventionTag {
  // Pull the convention from the "written" if it has one,
  // otherwise the symbol's convention for the generic types.
  if (written != nullptr and written->GetConvention() != nullptr) {
    return written->GetConvention()->Tag();
  }

  return Kind == TypeKind::GnTypeArg
    ? Convention
    : ConventionTag::MOV;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::InvalidateFqNameCache() const -> void {
  // Clear caches.
  _CachedFqName = nullptr;
  _CachedFqNameGen = 0;
  _CachedMangledName.clear();
  _CachedMangledNameLinkageGen = 0;
  _CachedMangledNameStructureGen = 0;
}

/// [CHECKED]
auto spp::analyse::scopes::VariableSymbol::GetVisibility() const
  -> asts::utils::Visibility {
  return VisibilityFrom != nullptr
    ? VisibilityFrom->Visibility.first
    : VisibilityFallback;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::GetVisibility() const
  -> asts::utils::Visibility {
  if (VisibilityFrom != nullptr) { return VisibilityFrom->Visibility.first; }
  return InstanceOf != nullptr
    ? InstanceOf->GetVisibility()
    : VisibilityFallback;
}

SPP_MOD_END
