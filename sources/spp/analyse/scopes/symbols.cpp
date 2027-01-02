module;
#include <spp/macros.hpp>

module spp.analyse.scopes.symbols;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.type_members;
import spp.asts.class_prototype_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_ast;
import spp.asts.type_postfix_expression_operator_nested_type_ast;
import spp.asts.type_statement_ast;
import spp.asts.type_unary_expression_ast;
import spp.asts.type_unary_expression_operator_namespace_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.per_compile;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeIdArg);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ClassPrototypeAst);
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
use_alias(spp::asts, TypeUnaryExpressionAst);
use_alias(spp::asts, TypeUnaryExpressionOperatorNamespaceAst);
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
    /// Every generic parameter of the compile by its identity ("ParamId"): type and comp parameters as registered, and
    /// the variadic packs given one ("GnPackParamId": by pack, and each identity's name). Cleared whole with the tree.
    struct GnRegistry {
      spp::Map<std::uint64_t, TypeSymbol*> TypeParams;
      spp::Map<std::uint64_t, VariableSymbol*> CompParams;
      spp::Map<void const*, std::uint64_t> PackIds;
      spp::Map<std::uint64_t, spp::utils::InternedId> PackNames;
    };
  }

  static auto NextTypeSymbolSerial() -> std::uint64_t;

  /// Have the parameter a symbol is or binds ("param", if any) resolve what it
  /// declares ("GenericParameterAst::QueryHeader"), if it has not and can now.
  static auto QueryParamHeader(asts::GenericParameterAst *param) -> void;

  /// The one place reading a type makes an instantiation: what "id" (already read where "scope" reads it) names,
  /// made there. Each reader decides when it may make.
  static auto MakeOnRead(
    Scope const &scope, TypeId id) -> TypeSymbol*;

  /// Whether "id" is "!" ("Never"), by the identity "Never" is stamped with.
  static auto IsNeverId(TypeId id) -> bool;

  /// "id" read where "scope" reads it: as it is in its own symbol's ("owner") scope, else through the scope's bindings.
  static auto ReadIdIn(
    Opt<TypeSymbol const&> owner, TypeId id, Scope const &scope) -> TypeId;

  /// What "TypeRef::Of" and "TypeRef::ForKindCheck" start from for a symbol: its bare identity read in "scope", and
  /// the symbol with an alias opened to its target ("make": the target's instance made if missing).
  static auto OpenSymbolIn(
    TypeSymbol const &sym, Scope const &scope, bool make) -> Pair<TypeId, TypeSymbol*>;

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
  /// chain ("IsZeroType", "IsMustUse", thread safety).
  static auto DirectMarker(
    TypeSymbol const &sym, bool TypeSymbol::TypeMarkers::*flag) -> bool;

  /// Whether a generic parameter was declared as "T: ThreadSafe"
  /// constrained, which is the only thing that can make an
  /// unbound generic safe.
  static auto HasThreadSafeConstraint(
    TypeSymbol const &sym) -> bool;

  static auto IsThreadSafeRec(
    Opt<TypeSymbol const&> sym,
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
    Opt<TypeSymbol const&> sym,
    spp::Set<TypeSymbol const*> &seen)
    -> bool;

  static auto Gns() -> GnRegistry&;

  /// Follow "next" from "start" until it gives null or a symbol already passed, and answer the last reached: an alias
  /// or "use" chain, whose cycle is rejected where it is declared but can be followed before then.
  template <typename S, typename Next>
  static auto FollowChain(S *start, Next &&next) -> S*;

  /// The super class's scope, if "scope" is an extension block's: what is
  /// declared there overrides one of its members. Null for any other scope.
  static auto SuperScopeOverriddenIn(Scope const *scope) -> Scope const*;
}

auto spp::analyse::scopes::SuperScopeOverriddenIn(
  Scope const *const scope) -> Scope const* {
  auto const *const ext = scope != nullptr ? asts::AstAs<SupPrototypeExtensionAst>(scope->AstNode) : nullptr;
  if (ext == nullptr or ext->Name->IsCompilerGeneratedType()) { return nullptr; }
  auto const *const super = scope->FindTypeSymbol(FromPtr(ext->SuperCls.get()));
  return super != nullptr ? super->LinkedScope : nullptr;
}

auto spp::analyse::scopes::NextTypeSymbolSerial() -> std::uint64_t {
  static auto serial = static_cast<std::uint64_t>(0);
  return ++serial;
}

auto spp::analyse::scopes::ReadIdIn(
  Opt<TypeSymbol const&> owner, const TypeId id, Scope const &scope) -> TypeId {
  return owner.has_value() and owner->LinkedScope == &scope ? id : scope.ReadIn(id);
}

auto spp::analyse::scopes::OpenSymbolIn(
  TypeSymbol const &sym, Scope const &scope, const bool make) -> Pair<TypeId, TypeSymbol*> {
  const auto id = ReadIdIn(sym, BareOf(scope.TypeIdOfSymbol(sym)), scope);
  return {id, sym.Alias != nullptr ? sym.AliasTarget(scope, make) : const_cast<TypeSymbol*>(&sym)};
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
  const auto pid = params != nullptr ? params->ParamIdNamed(spp::utils::Intern(name)) : spp::Nullopt;
  return pid.has_value() ? FindArgOf(HeaderOf(inst.Id).Args, *pid) : spp::Nullopt;
}

auto spp::analyse::scopes::FindOrMakeTypeSymbol(
  Scope const &scope, TypeAst const &type) -> TypeSymbol* {
  // Find the type symbol. If there is type symbol for the type name, then
  // return it.
  if (const auto sym = scope.FindTypeSymbol(type); sym != nullptr) {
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
    const auto makes = open->InstanceOf != nullptr and open->Kind == TypeKind::Cls;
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

auto spp::analyse::scopes::DirectMarker(
  TypeSymbol const &sym, bool TypeSymbol::TypeMarkers::*flag) -> bool {
  // Look at a symbol and move through its derivations to check
  // the "flag", such as thread safety etc.
  for (auto const *s = &sym; s != nullptr; s = s->DerivesFromSymbol.get()) {
    if (s->Markers.*flag) { return true; }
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
  return genex::any_of(sym.Constraints(), [&](auto const &c) {
    const auto head = TypeRef::ForKindCheck(*c, *scope);
    return head.KindSymbol() != nullptr and head.IsA(*THREAD_SAFE, *scope);
  });
}

auto spp::analyse::scopes::IsThreadSafeRec(
  Opt<TypeSymbol const&> sym,
  spp::Set<TypeSymbol const*> &seen)
  -> bool {
  using spp::analyse::utils::type_members::GetAllAttrs;
  using namespace spp::asts::generate::common_types_precompiled;

  // A symbol that could not be resolved is not evidence
  // of a hazard. A type reached twice ie via a cycle,
  // adds nothing the first visit did not already account for.
  if (not sym.has_value()) { return true; }
  if (not seen.insert(ToPtr(sym)).second) { return true; }

  // A hazard stays one however it is wrapped.
  if (DirectMarker(*sym, &TypeSymbol::TypeMarkers::ThreadHazard)) {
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
    if (bound != ToPtr(sym) and not bound->IsGn()) { return IsThreadSafeRec(*bound, seen); }
    const auto ok = HasThreadSafeConstraint(*sym);
    return ok;
  }

  // Unsafe if anything it holds is.
  return not AnyHeldType(*sym, [&](TypeSymbol const *held) { return not IsThreadSafeRec(FromPtr(held), seen); });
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
    const auto kind_sym = scope->FindTypeSymbol(FromPtr(kind.get()));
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
  // A pack argument ("Tup[..Items]") is its elements ("TypeArgRefs"): read as one id, it found no symbol, and a tuple
  // holding a hazard passed as safe.
  if (IsCompilerKind(sym, {TUP, VAR, ARR, NON_NULL, GEN, GEN_ONCE, FUT}) and sym.Id != nullptr) {
    auto const &head = HeaderOf(sym.Id);
    if (head.IsVariant) {
      for (const auto member : head.VariantMembers) {
        if (visit(sym.LinkedScope->FindTypeSymbolById(member))) { return true; }
      }
    }
    else if (head.Kind == TypeKey::Tag::Inst) {
      for (auto const &arg : sym.TypeArgRefs()) { if (visit(arg.Symbol)) { return true; } }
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
  Opt<TypeSymbol const&> sym,
  spp::Set<TypeSymbol const*> &seen)
  -> bool {
  using namespace spp::asts::generate::common_types_precompiled;

  // An unresolved type could be anything. A type reached twice (a cycle) adds nothing to its first visit.
  if (not sym.has_value()) { return true; }
  if (not seen.insert(ToPtr(sym)).second) { return false; }

  // Borrows are second class: only a closure's environment (any function value, a "$" mock included), a coroutine's
  // frame (a class extending a generator holds one: "Iterator") or a future can carry one.
  if (sym->IsMock() or IsCompilerKind(*sym, {FUN_MOV, FUN_MUT, FUN_REF, GEN, GEN_ONCE, FUT})) { return true; }
  if (utils::type_members::GenHandleCountOf(*sym) != 0) { return true; }

  // A bound generic answers as what it is bound to; an unbound one could be a closure.
  if (sym->IsGn()) {
    const auto bound = sym->LinkedSymbol();
    if (bound != ToPtr(sym) and not bound->IsGn()) { return CanHoldBorrowsRec(*bound, seen); }
    return true;
  }

  return AnyHeldType(*sym, [&](TypeSymbol const *held) { return CanHoldBorrowsRec(FromPtr(held), seen); });
}

auto spp::analyse::scopes::Gns() -> GnRegistry& {
  static auto registry = spp::utils::PerCompile<GnRegistry>();
  return *registry;
}

template <typename S, typename Next>
auto spp::analyse::scopes::FollowChain(S *start, Next &&next) -> S* {
  auto *s = start;
  auto passed = PassedAliases<S>{s};
  for (auto *n = next(s); n != nullptr and not genex::contains(passed, n); n = next(s)) {
    passed.emplace_back(n);
    s = n;
  }
  return s;
}

auto spp::analyse::scopes::QueryParamHeader(asts::GenericParameterAst *const param) -> void {
  if (param == nullptr or param->HeaderPart().HasBegun()) { return; }
  if (const auto tree = utils::on_demand::TreeToQuery(); tree.has_value()) {
    auto meta = asts::meta::CompilerMetaData();
    meta.Depth = asts::meta::TypeDepth::kResolve;
    param->QueryHeader(*param, ScopeManager(*tree), meta);
  }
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
  Param(that.Param),
  IsMutable(that.IsMutable),
  AliasSymbol(that.AliasSymbol),
  ViewRoot(that.ViewRoot),
  ViewSteps(that.ViewSteps),
  IndirectFnType(that.IndirectFnType),
  VisibilityFallback(that.VisibilityFallback),
  VisibilityFrom(that.VisibilityFrom),
  MemInfo(that.MemInfo->Clone()),
  LlvmInfo(MakeShared<codegen::LlvmVarSymbolInfo>()),
  CompTimeValue(that.CompTimeValue),
  BoundCompId(that.BoundCompId) {
  LlvmInfo->Alloca = that.LlvmInfo->Alloca;
  LlvmInfo->ValueType = that.LlvmInfo->ValueType;
}

spp::analyse::scopes::VariableSymbol::~VariableSymbol() = default;

auto spp::analyse::scopes::VariableSymbol::OwnCompTimeValue() -> ExpressionAst* {
  if (CompTimeValue != nullptr and CompTimeValue.use_count() > 1) {
    CompTimeValue = AstCloneShared(CompTimeValue.get());
  }
  return CompTimeValue.get();
}

auto spp::analyse::scopes::RegisterGnTypeParam(TypeSymbol &param) -> void {
  Gns().TypeParams[param.OwnParamId] = &param;
}

auto spp::analyse::scopes::FindGnTypeParamById(const std::uint64_t id) -> TypeSymbol* {
  const auto hit = Gns().TypeParams.find(id);
  return hit != Gns().TypeParams.end() ? hit->second : nullptr;
}

auto spp::analyse::scopes::RegisterGnCompParam(VariableSymbol &param) -> void {
  Gns().CompParams[param.OwnParamId] = &param;
}

auto spp::analyse::scopes::FindGnCompParamById(const std::uint64_t id) -> VariableSymbol* {
  const auto hit = Gns().CompParams.find(id);
  return hit != Gns().CompParams.end() ? hit->second : nullptr;
}

auto spp::analyse::scopes::GnPackParamId(
  void const *pack, Str const &name) -> std::uint64_t {
  // Minted the first time a pack is asked for, and the same identity every time after.
  auto &gns = Gns();
  if (const auto hit = gns.PackIds.find(pack); hit != gns.PackIds.end()) { return hit->second; }
  const auto id = NextGnParamId();
  gns.PackIds.emplace(pack, id);
  gns.PackNames.emplace(id, spp::utils::Intern(name));
  return id;
}

auto spp::analyse::scopes::ParamNameId(
  const std::uint64_t id) -> spp::utils::InternedId {
  // "Self" is parameter 0; otherwise whichever registry holds the identity.
  if (id == 0) { return TypeIdentifierAst::SelfNameId(); }
  if (auto const *const type = FindGnTypeParamById(id); type != nullptr) { return type->Name->NameId(); }
  if (auto const *const comp = FindGnCompParamById(id); comp != nullptr) { return comp->Name->NameId(); }
  const auto hit = Gns().PackNames.find(id);
  return hit != Gns().PackNames.end() ? hit->second : spp::utils::InternedId::Empty;
}

auto spp::analyse::scopes::NameTypeIdOf(
  TypeSymbol const &sym)
  -> TypeId {
  if (const auto param = sym.ParamId(); param != 0) { return ParamTypeId(param); }
  if (sym.Kind == TypeKind::Self) { return ParamTypeId(0); }
  if (sym.InstanceOf != nullptr and sym.Id != nullptr) { return sym.Id; }
  auto key = TypeKey();
  key.PushSymbol(sym);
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

auto spp::analyse::scopes::TypeSymbol::IsCopyable() const -> bool {
  auto settled = true;
  return _IsCopyable(settled);
}

auto spp::analyse::scopes::TypeSymbol::_IsCopyable(bool &settled) const -> bool {
  // A named function's mock carries nothing at runtime (its type alone says
  // which function it is), and a closure's captures decided it.
  if (Kind == TypeKind::FnMock) { return true; }
  if (Kind == TypeKind::ClosureMock) { return Markers.Copyable; }

  // A generic parameter is what it is bound to.
  if (IsGn()) {
    if (const auto bound = AsBound(); bound != this) {
      settled = false;
      return bound->_IsCopyable(settled);
    }
  }
  if (IsSelf() or LinkedScope == nullptr) {
    return DerivesFromSymbol != nullptr and DerivesFromSymbol->_IsCopyable(settled);
  }

  // Asked tens of thousands of times by the memory analysis, so a settled
  // answer is kept while its inputs stand. A class met again inside itself is
  // taken to be copyable: its other attributes decide.
  const auto sups = LinkedScope->GetSupScopes();
  if (CopyableCache.has_value() and CopyableCache->Over == LinkedScope and CopyableCache->Sups == sups.Token()) {
    return CopyableCache->Copyable;
  }
  CopyableCache = CopyableAnswer{.Over = LinkedScope, .Sups = sups.Token(), .Copyable = true};
  auto own_settled = LinkedScope->Sups == Scope::SupsState::kSettled;

  const auto copyable = [&] {
    // "Copy" itself, or a type it is superimposed over directly: a class does
    // not take it from a super class, so each says for itself whether it is
    // copied. A parameter's direct super scopes are its constraints'.
    const auto is_copy = [](Scope const *s) {
      return s->LinkedTypeSymbol != nullptr and utils::marker_sups::IsCopyMarker(TypeRef::ForKindCheck(*s), *s);
    };
    if (not is_copy(LinkedScope) and not genex::any_of(LinkedScope->GetDirectSupScopes(), is_copy)) { return false; }

    // A parameter has no attributes, and a template's are judged in each of
    // its instances: "Copy" over a generic class only holds for one whose
    // attributes are all copyable, as copying "P[Str]" would copy the "Str",
    // which is then destroyed twice. Such an instance moves.
    auto const &cls = *LinkedSymbol();
    if (Kind == TypeKind::GnTypeParam or (cls.InstanceOf == nullptr and not cls.IsConcrete)) { return true; }
    return genex::all_of(utils::type_members::GetAllAttrs(*this), [&own_settled](auto const &attr) {
      auto const *const attr_sym = get<1>(attr).Symbol;
      return attr_sym == nullptr or attr_sym->_IsCopyable(own_settled);
    });
  }();

  // Written whole: working it out can attach a scope, and start this again.
  CopyableCache = own_settled
    ? Opt<CopyableAnswer>(CopyableAnswer{.Over = LinkedScope, .Sups = sups.Token(), .Copyable = copyable})
    : Nullopt;
  settled = settled and own_settled;
  return copyable;
}

auto spp::analyse::scopes::TypeSymbol::IsZeroType() const -> bool {
  return DirectMarker(*this, &TypeSymbol::TypeMarkers::ZeroType);
}

auto spp::analyse::scopes::TypeSymbol::IsMustUse() const -> bool {
  return DirectMarker(*this, &TypeSymbol::TypeMarkers::MustUse);
}

auto spp::analyse::scopes::TypeSymbol::IsGn() const -> bool {
  return Kind == TypeKind::GnTypeParam or Kind == TypeKind::GnTypeArg;
}

auto spp::analyse::scopes::TypeSymbol::IsBound() const -> bool {
  return Kind == TypeKind::GnTypeArg and (LinkedSymbol() != this or BoundTypeId != nullptr);
}

auto spp::analyse::scopes::TypeSymbol::IsBoundToSelf() const -> bool {
  return Kind == TypeKind::GnTypeArg and LinkedSymbol() == this
    and BoundTypeId != nullptr
    and spp::analyse::scopes::BareOf(BoundTypeId) == spp::analyse::scopes::ParamTypeId(0);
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
  return IsThreadSafeRec(*this, seen);
}

auto spp::analyse::scopes::TypeRef::CanHoldBorrows() const -> bool {
  return Symbol != nullptr and Symbol->CanHoldBorrows();
}

auto spp::analyse::scopes::TypeSymbol::CanHoldBorrows() const -> bool {
  auto seen = Set<TypeSymbol const*>();
  return CanHoldBorrowsRec(*this, seen);
}

auto spp::analyse::scopes::VariableSymbol::IsGn() const -> bool {
  return Kind == VariableKind::GnCompParam or Kind == VariableKind::GnCompArg;
}

auto spp::analyse::scopes::VariableSymbol::IsBound() const -> bool {
  return BoundCompVal() != nullptr;
}

auto spp::analyse::scopes::VariableSymbol::IsBorrow() const -> bool {
  return (MemInfo != nullptr and MemInfo->AstBorrowed != nullptr) or (Type != nullptr and Type->GetConvention() != nullptr);
}

auto spp::analyse::scopes::VariableSymbol::IsCompTime() const -> bool {
  // Everything with no runtime storage of its own: a "cmp"
  // constant, a function's mock constant, an import (which only
  // names one of them), and a comp generic.
  return Kind == VariableKind::Constant or Kind == VariableKind::FnMock or IsImport() or IsGn();
}

auto spp::analyse::scopes::VariableSymbol::IsImport() const -> bool {
  return Kind == VariableKind::Import;
}

auto spp::analyse::scopes::VariableSymbol::BoundCompVal() const -> ExpressionAst* {
  // Only a comp generic carries a binding, and only once an
  // argument has been given for it.
  return Kind == VariableKind::GnCompArg ? CompTimeValue.get() : nullptr;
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

  // Fully qualify the name from the root scope: the outermost namespace, then each inner one as a member of it.
  const auto ns_path = ScopeDefinedIn->NsPath();
  if (ns_path.empty()) { return Name; }
  Unique<ExpressionAst> qualified_name = AstClone(ns_path.front());
  for (auto const *const ns : ns_path | genex::views::drop(1)) {
    auto ns_name = MakeShared<IdentifierAst>(ns->PosStart(), ns->NameId());
    auto ns_op = MakeUnique<PostfixExpressionOperatorStaticMemberAccessAst>(nullptr, std::move(ns_name));
    qualified_name = MakeUnique<PostfixExpressionAst>(std::move(qualified_name), std::move(ns_op));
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
  Param(that.Param),
  BoundTypeId(that.BoundTypeId),
  DerivesFromSymbol(that.DerivesFromSymbol),
  VisibilityFallback(that.VisibilityFallback),
  VisibilityFrom(that.VisibilityFrom),
  Convention(that.Convention),
  Markers(that.Markers),
  Serial(NextTypeSymbolSerial()) {
  // Shared rather than cloned: an alias's description is
  // fixed once resolved, and a copy in a block's instance
  // builds its own ("MakeSupInstance") rather than mutating
  // one it was handed.
  Alias = that.Alias;
  LlvmInfo = that.LlvmInfo;
}

spp::analyse::scopes::TypeSymbol::~TypeSymbol() = default;

auto spp::analyse::scopes::TypeSymbol::NeedsDeepCopy() const -> bool {
  // An alias is rewritten per instantiation, and a method's "$" mock is the instantiation's own: its function type is
  // read with the block's bindings ("Box[S32]::$get" is a "FunRef[(&Box[S32],), S32]"), so it is not the template's.
  return Alias != nullptr or Kind == TypeKind::FnMock;
}

auto spp::analyse::scopes::TypeSymbol::GnParams() const -> GenericParameterGroupAst* {
  if (Alias != nullptr) { return Alias->Params.get(); }
  return Type != nullptr ? Type->GnParamGroup.get() : nullptr;
}

auto spp::analyse::scopes::TypeSymbol::FirstGnParamId() const -> std::uint64_t {
  if (Type == nullptr or Type->GnParamGroup == nullptr or Type->GnParamGroup->Params.empty()) { return 0; }
  return Type->GnParamGroup->Params.front()->ParamId();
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
  BoundTypeId = nullptr;
  DerivesFromSymbol = const_cast<TypeSymbol&>(target).SharedFromThis<TypeSymbol>();
  LlvmInfo = target.LlvmInfo;
  InvalidateFqNameCache();
}

auto spp::analyse::scopes::TypeSymbol::BindTo(
  TypeSymbol const &target) -> void {
  Type = target.Type;
  LinkedScope = target.LinkedScope;
  BoundTypeId = nullptr;
  Markers = target.Markers;
  TypeConstraints = target.TypeConstraints;
  Param = target.Param;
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

auto spp::analyse::scopes::VariableSymbol::UseTarget() const -> VariableSymbol* {
  return FollowChain(const_cast<VariableSymbol*>(this), [](VariableSymbol const *s) -> VariableSymbol* {
    // What the named namespace declares itself, as "ns::x" reaches nothing its
    // parents declare. Kept once found, so not looked for until every name is
    // declared: before then, a later declaration can still take the name.
    if (s->IsImport() and s->AliasSymbol == nullptr and utils::on_demand::TreeToQuery().has_value()) {
      auto const &path = *s->CompTimeValue->As<PostfixExpressionAst>();
      auto const *const ns = s->ScopeDefinedIn->FindNsScope(*path.Lhs);
      s->AliasSymbol = ns != nullptr ? ns->FindVarSymbol(FromPtr(s->Name.get()), true) : nullptr;
    }
    return s->AliasSymbol;
  });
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
    return make ? FindOrMakeTypeSymbol(*where, resolved) : where->FindTypeSymbol(resolved);
  };
  return FollowChain(const_cast<TypeSymbol*>(this), [&](TypeSymbol const *s) -> TypeSymbol* {
    if (s->Alias == nullptr or s->Alias->Resolved == nullptr) { return nullptr; }
    auto const &resolved = *s->Alias->Resolved;
    auto *next = read(s->Alias->WrittenIn, resolved);
    if (next == nullptr) { next = read(s->LinkedScope, resolved); }
    return next != nullptr ? next : read(&scope, resolved);
  });
}

auto spp::analyse::scopes::TypeSymbol::AliasTargetId(
  const TypeId args) const -> TypeId {
  if (Alias == nullptr or Alias->Resolved == nullptr) { return nullptr; }
  auto const &resolved = *Alias->Resolved;
  auto const *const where = Alias->WrittenIn;
  // Its stamp, unless that still has an unresolved part (stamped before "Buf::n" could be read): then keyed again,
  // and kept once that keys resolved (a stamp is not rewritten: stamps drive lookups).
  auto target = resolved.LastTypePart()->StampedTypeId();
  if ((target == nullptr or target->HasUnresolved) and where != nullptr) {
    auto &keyed = Alias->_Keyed;
    if (keyed.From == Alias->Resolved and keyed.In == where) { target = keyed.Target; }
    else {
      target = where->TypeIdOf(resolved);
      if (target != nullptr and not target->HasUnresolved) { keyed = {Alias->Resolved, where, target}; }
    }
  }
  if (target == nullptr or args == nullptr or Alias->Params == nullptr) { return target; }

  // The alias's own parameters bound to the arguments; an enclosing block's, which the target can name too, are left.
  // Qualified: GCC ICEs ("lookup_mark") on the unqualified lookup from this member.
  const auto params = spp::analyse::scopes::ParamsDeclaredBy(*Alias->Params);
  return SubstituteTypeId(target, spp::analyse::scopes::BindingsOfArgs(args, params));
}

auto spp::analyse::scopes::TypeSymbol::UseTarget() const -> TypeSymbol* {
  // Followed as "AliasTarget" is, stopping on an alias it has passed: a cycle
  // of "use"s is rejected where one is declared, but can be followed before
  // then.
  return FollowChain(const_cast<TypeSymbol*>(this), [](TypeSymbol const *s) -> TypeSymbol* {
    auto const *const alias = s->Alias.get();
    if (alias == nullptr or not alias->IsFromUseStmt or alias->WrittenIn == nullptr or alias->Written == nullptr) {
      return nullptr;
    }
    return alias->WrittenIn->FindHeadSymbol(*alias->Written);
  });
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
  if (IsBoundToSelf()) { return ScopeDefinedIn->TypeAstOf(BoundTypeId); }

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
    // defaulted "Str[A]") keeps the bare name. Todo: nothing
    // outside the block finds that name, so "pick[F](f: F)"
    // given "W[S32]::get" is E26 (red test in the static member
    // access suite). Name it through the owner's instance.
    const auto owner_name = AstName(*sup_node);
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
      MakeUnique<TypePostfixExpressionOperatorNestedTypeAst>(nullptr, AstCloneShared(Name)));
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
  auto qualified_name = records_id ? AstCloneShared(Name) : shared_cast<TypeAst>(Name);
  for (auto const *const ns : LinkedScope->Parent->NsPath() | genex::views::reverse) {
    auto ns_name = MakeShared<IdentifierAst>(ns->PosStart(), ns->NameId());
    auto ns_op = MakeShared<TypeUnaryExpressionOperatorNamespaceAst>(std::move(ns_name));
    qualified_name = MakeShared<TypeUnaryExpressionAst>(std::move(ns_op), std::move(qualified_name));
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

auto spp::analyse::scopes::SplicedArgsOf(const TypeId id) -> Vec<TypeIdArg> {
  if (id == nullptr or spp::analyse::scopes::HeaderOf(id).Kind != TypeKey::Tag::Inst) { return {}; }
  auto out = Vec<TypeIdArg>();
  for (auto const &arg : spp::analyse::scopes::ArgsOf(spp::analyse::scopes::HeaderOf(id).Args)) {
    if (spp::analyse::scopes::IsPackTypeId(arg.TypeVal)) {
      for (const auto elem : spp::analyse::scopes::HeaderOf(arg.TypeVal).PackElements) {
        out.push_back({.TypeVal = elem});
      }
    }
    else if (spp::analyse::scopes::IsPackCompId(arg.CompVal)) {
      for (const auto elem : arg.CompVal->Kids) { out.push_back({.CompVal = elem}); }
    }
    else { out.push_back(arg); }
  }
  return out;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::TypeArgRefs() const -> Vec<TypeRef> {
  // The instance's type arguments, by identity, as refs: a type pack's list as its elements ("Tup[S32, Bool]" is
  // "S32", "Bool").
  auto const &inst = *LinkedSymbol();
  auto types = Vec<TypeRef>();
  if (inst.LinkedScope == nullptr) { return types; }
  for (auto const &arg : spp::analyse::scopes::SplicedArgsOf(inst.Id)) {
    if (arg.TypeVal != nullptr) { types.emplace_back(TypeRef::Of(arg.TypeVal, *inst.LinkedScope)); }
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
  // An instantiation is the identity it is filed under; anything else is keyed once it keys resolved.
  if (InstanceOf != nullptr and Id != nullptr) { return Id; }
  if (_GnSelfId != nullptr) { return _GnSelfId; }
  if (ScopeDefinedIn == nullptr) { return nullptr; }
  const auto id = ScopeDefinedIn->TypeIdOf(*GnSelfName());
  const auto out = id != nullptr ? id : ScopeDefinedIn->TypeIdOfSymbol(*this);
  if (out != nullptr and not out->HasUnresolved) { _GnSelfId = out; }
  return out;
}

/// [CHECKED]
spp::analyse::scopes::TypeRef::TypeRef(
  Opt<TypeSymbol&> resolved,
  const TypeId id,
  const ConventionTag conv,
  const bool never) :
  Symbol(ToPtr(resolved)),
  Conv(conv),
  IsNever(never),
  Id(resolved.has_value() ? BareOf(id) : nullptr) {
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::FromId(
  Scope const &scope, const TypeId id, Opt<TypeSymbol&> open, const ConventionTag conv,
  const bool never, const OnMissing missing) -> TypeRef {
  // Find the type symbol by its id (as long as it doesn't
  // contain "Self"). Make the symbol if it's missing and
  // the flag allows creation: from an open instantiation, or
  // from an alias left as it is, its target not made yet.
  auto sym = id != nullptr and not id->HasSelf ? scope.FindTypeSymbolById(id) : nullptr;
  const auto can_make = open.has_value() and (open->Alias != nullptr
    ? IsClosedTypeId(id)
    : open->InstanceOf != nullptr and open->Kind == TypeKind::Cls);
  if (missing == OnMissing::Make and sym == nullptr and id != nullptr
    and not id->HasSelf and can_make and HeaderOf(id).IsInstance()) {
    ignore = MakeOnRead(scope, id);
    sym = scope.FindTypeSymbolById(id);
  }

  // Build the type ref from the symbol and the carried
  // flags.
  return TypeRef(
    FromPtr(sym != nullptr ? sym : missing == OnMissing::Null ? nullptr : ToPtr(open)),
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
      return TypeRef(FromPtr(sym), id, static_cast<ConventionTag>(HeaderOf(id).Conv), type.IsNeverType());
    }
  }

  // Find the symbol if it exists in the provided scope, otherwise create it.
  const auto found = FindOrMakeTypeSymbol(scope, type);
  if (found == nullptr) { return TypeRef(); }

  // Build the type ref from the newly created "found",
  // which is a found or monomorphised
  return FromId(
    scope, scope.TypeIdOf(type), FromPtr(found->AliasTarget(scope)),
    found->HeldConvention(type), type.IsNeverType());
}

/// [CHECKED]
auto spp::analyse::scopes::TypeRef::Of(
  TypeSymbol &sym, Scope const &scope,
  const Opt<ConventionTag> conv,
  const OnMissing missing) -> TypeRef {
  // The bare identity here and the symbol with its alias opened, then the instance "FromId" finds (or makes).
  const auto [id, open] = OpenSymbolIn(sym, scope, true);
  return FromId(
    scope, id, FromPtr(open), conv.value_or(id != nullptr ? static_cast<ConventionTag>(HeaderOf(id).Conv) : sym.HeldConvention()),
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
    scope, id, Nullopt, conv.value_or(own_conv),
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
  return found != nullptr ? TypeRef(FromPtr(found), id, ref.Conv, ref.IsNever) : ref;
}

auto spp::analyse::scopes::TypeRef::ForKindCheck(
  TypeSymbol const &sym, Scope const &scope) -> TypeRef {
  // "Template" reads only the identity and the symbol, so the instantiation filed under it is not looked up.
  const auto [id, open] = OpenSymbolIn(sym, scope, false);
  return TypeRef(FromPtr(open), id, ConventionTag::MOV, false);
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
  const auto id = ReadIdIn(FromPtr(Symbol), Id, scope);

  // Use the new id to build a type ref from the "FromId"
  // method.
  return FromId(
    scope, id, FromPtr(Symbol), Conv, IsNever, missing);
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
    scope, SubstituteTypeId(Id, subst), FromPtr(Symbol), Conv,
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
  if (Symbol != nullptr and Symbol->InstanceOf != nullptr and Symbol->Kind == TypeKind::Cls) {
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

auto spp::analyse::scopes::ConventionFits(
  const ConventionTag declared, const ConventionTag given) -> bool {
  if (declared == given) { return true; }
  if (declared == ConventionTag::MOV or given == ConventionTag::MOV) { return false; }
  return not(declared == ConventionTag::MUT and given == ConventionTag::REF);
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
  auto sym = scope.FindTypeSymbol(tmpl);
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
auto spp::analyse::scopes::VariableSymbol::QueryType() const -> void {
  if (Kind == VariableKind::Attribute) {
    utils::type_members::QueryFields(*this);
    return;
  }
  if (Kind == VariableKind::GnCompParam) {
    QueryParamHeader(Param);
    return;
  }
  // A function's mock too: its statement holds its type.
  if (Stmt == nullptr or Stmt->TypePart().IsDone() or Stmt->TypePart().IsRunning()) { return; }
  if (const auto tree = utils::on_demand::TreeToQuery(); tree.has_value()) {
    Stmt->QueryType(*Name, ScopeManager(*tree), asts::meta::CompilerMetaData());
  }
}

auto spp::analyse::scopes::VariableSymbol::Constraints() const -> Vec<CompConstraintAtom> const& {
  static const auto kNone = Vec<CompConstraintAtom>();
  QueryParamHeader(Param);
  return Param != nullptr ? Param->GetCompConstraints() : kNone;
}

auto spp::analyse::scopes::TypeSymbol::Constraints() const -> Vec<Shared<TypeAst>> const& {
  if (not TypeConstraints.empty()) { QueryParamHeader(Param); }
  return TypeConstraints;
}

auto spp::analyse::scopes::VariableSymbol::TypeRefIn(
  Scope const &scope) const -> TypeRef {
  // Take the current type and re-create it in the provided
  // scope. Null guard (should never be hit).
  QueryType();
  return Type != nullptr ? TypeRef::Of(*Type, scope) : TypeRef{};
}

auto spp::analyse::scopes::TypeSymbol::HeldConvention(
  Opt<TypeAst const&> written) const -> ConventionTag {
  // Pull the convention from the "written" if it has one,
  // otherwise the symbol's convention for the generic types.
  if (written.has_value() and written->GetConvention() != nullptr) {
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
  _CachedMangledNameGen = 0;
}

/// [CHECKED]
auto spp::analyse::scopes::VariableSymbol::GetVisibility() const
  -> asts::utils::Visibility {
  if (VisibilityFrom == nullptr) { return VisibilityFallback; }
  if (auto const *const super = SuperScopeOverriddenIn(ScopeDefinedIn); super != nullptr) {
    auto const *const base = super->FindVarSymbol(FromPtr(Name.get()), true);
    if (base != nullptr and base != this) { return base->GetVisibility(); }
  }
  return VisibilityFrom->Visibility.first;
}

/// [CHECKED]
auto spp::analyse::scopes::TypeSymbol::GetVisibility() const
  -> asts::utils::Visibility {
  if (VisibilityFrom != nullptr) {
    if (auto const *const super = SuperScopeOverriddenIn(ScopeDefinedIn); super != nullptr) {
      auto const *const base = super->FindTypeSymbol(FromPtr(Name.get()), true);
      if (base != nullptr and base != this) { return base->GetVisibility(); }
    }
    return VisibilityFrom->Visibility.first;
  }
  return InstanceOf != nullptr
    ? InstanceOf->GetVisibility()
    : VisibilityFallback;
}

SPP_MOD_END
