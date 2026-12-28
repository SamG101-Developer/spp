module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.scope;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbol_table;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.compiler.module_tree;
import spp.lex.tokens;
import spp.utils.error_formatter;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.numbers;
import spp.utils.ptr;
import spp.utils.stats;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::asts, AstCloneShared);
use_alias(spp::asts, ConventionTag);
use_alias(spp::asts, GenericArgumentAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);

namespace spp::analyse::scopes {
  using spp::Pair;
  using spp::Vec;
  using spp::analyse::scopes::Scope;
  using spp::analyse::scopes::TypeId;
  using spp::analyse::scopes::TypeSymbol;
  using spp::asts::IdentifierAst;
  using spp::asts::TypeAst;
  using spp::asts::TypeIdentifierAst;

  /// The aliases being keyed through their targets: a target that names its own alias (directly or down a chain) is keyed
  /// as the alias inside itself rather than expanded without end.
  static thread_local auto keying_aliases = Set<spp::analyse::scopes::TypeSymbol const*>();

  namespace {

    /// What keying a type by its stamp came to: keyed; the symbol its stamp names here, for the caller to key; no
    /// stamp, or one naming nothing made yet, so it is looked up by name; or an open instantiation of an alias, which
    /// is not looked up by name (its spelling names the alias's parameters where it was written, not here) but keyed
    /// from its written arguments ("KeyUnmade").
    enum class StampKeying { Keyed, Symbol, ByName, OpenAlias };

    /// "KeyStamped"'s outcome, with the symbol for "StampKeying::Symbol".
    struct StampedKey {
      StampKeying How;
      TypeSymbol const *Sym = nullptr;
    };
  }

  /// Whether "id" can be stamped on a written type as the identity it was written with ("StampTypeId"): it reads
  /// the same wherever the stamp is read - no "Self" (parameter 0, read as the reading scope's enclosing type) and
  /// nothing unresolved. Parameters are allowed: a stamp is read through the bindings where it is read.
  static auto IsStampableTypeId(const TypeId id) -> bool;

  /// The alias an identity names whole, when it is one: a name stamped as an alias ("NameTypeIdOf") is keyed as the
  /// alias's target when it is read, as the alias itself would be.
  static auto AliasHeadOf(
    const spp::analyse::scopes::TypeId id) -> spp::analyse::scopes::TypeSymbol const*;

  /// An alias keyed as its target ("TypeSymbol::AliasTargetId"). One already being keyed through (a target naming its
  /// own alias) is keyed as itself; one with no target as "unresolved"'s spelling, where given, else as itself.
  /// An alias in a generic block names the block's parameters: read through what "scope" binds them to, in an instance
  /// of the block. Not one whose target was read already ("MakeSupInstance"), as an argument can name the same
  /// parameter again ("Q = Vec[Q]").
  static auto KeyAliasTarget(
    TypeKey &out, Scope const &scope, TypeSymbol const &alias, Opt<TypeAst const&> unresolved) -> void;

  /// A type keyed by the identity stamped where it was written ("TypeAst::StampedTypeId"), before any lookup by name.
  /// An open class instantiation is that identity read here ("ReadIn"); an instantiation of an alias is the alias's
  /// target. An open instantiation of an alias names its arguments where it was written, which its own target is
  /// recorded in terms of: that target read here, else "StampKeying::OpenAlias". Anything else is the symbol its stamp
  /// names here ("Scope::FindBoundTypeSymbolById"), as "Scope::FindTypeSymbol" would answer it.
  static auto KeyStamped(
    TypeKey &out, Scope const &scope, TypeAst const &t) -> StampedKey;

  /// A name nothing resolves (an instantiation not made, reached by spelling) is keyed by what it names: its arguments
  /// recorded as the instantiation would record them ("RecordedArgsFor"), then an alias as its target with them
  /// substituted, a class as its template and them. True when "t" is keyed.
  static auto KeyUnmade(
    TypeKey &out, Scope const &scope, TypeAst const &t) -> bool;

  /// A binding ("T" bound to "Str", written "t" where it was written), keyed as it holds its value. What it is bound
  /// to, for "RawTypeKey" to key; null when the binding is keyed whole here.
  static auto KeyBinding(
    TypeKey &out, TypeSymbol const &sym, Opt<TypeAst const&> t) -> TypeSymbol const*;

  /// The key of a written type ("t"), or of a type already resolved to "given" (a "TypeRef"'s symbol), read in "scope".
  SPP_ATTR_HOT static auto RawTypeKey(
    Opt<TypeAst const&> t, Opt<TypeSymbol const&> given, Scope const &scope) -> TypeKey;
}

auto spp::analyse::scopes::IsStampableTypeId(const TypeId id) -> bool {
  return id != nullptr and not id->HasSelf and not id->HasUnresolved;
}

auto spp::analyse::scopes::AliasHeadOf(
  const spp::analyse::scopes::TypeId id) -> spp::analyse::scopes::TypeSymbol const* {
  using spp::analyse::scopes::HeaderOf;
  using spp::analyse::scopes::TypeKey;
  if (id == nullptr or HeaderOf(id).Kind != TypeKey::Tag::Symbol or HeaderOf(id).Conv != 0) { return nullptr; }
  auto const *const sym = HeaderOf(id).Symbol();
  return sym != nullptr and sym->Alias != nullptr ? sym : nullptr;
}

auto spp::analyse::scopes::KeyAliasTarget(
  TypeKey &out, Scope const &scope, TypeSymbol const &alias, Opt<TypeAst const&> unresolved) -> void {
  using spp::analyse::scopes::TypeKey;
  // Only the outermost keying of an alias expands it.
  const auto keying = spp::utils::functions::ScopedInsert(keying_aliases, &alias);
  if (not keying.Inserted()) {
    out.PushSymbol(alias);
    return;
  }
  const auto target = alias.AliasTargetId();
  if (target == nullptr) {
    if (unresolved.has_value()) { out.PushText(TypeKey::Tag::Unresolved, unresolved->ToString()); }
    else { out.PushSymbol(alias); }
    return;
  }

  // A target recorded as another alias (stamped before that alias's own statement resolved it) is that alias's target.
  if (auto const *const next = AliasHeadOf(target); next != nullptr) {
    KeyAliasTarget(out, scope, *next, Nullopt);
    return;
  }
  auto const *const where = alias.Alias->WrittenIn;
  const auto is_read_already = where == nullptr or where->ReadIn(target) != target;
  const auto read = is_read_already ? target : scope.ReadIn(target);
  out.PushSpliced(read != nullptr ? *read : *target);
}

auto spp::analyse::scopes::KeyStamped(
  TypeKey &out, Scope const &scope, TypeAst const &t) -> StampedKey {
  const auto written = t.LastTypePart()->StampedTypeId();
  if (written == nullptr) { return {.How = StampKeying::ByName}; }
  if (auto const *const alias = AliasHeadOf(written); alias != nullptr) {
    KeyAliasTarget(out, scope, *alias, Nullopt);
    return {.How = StampKeying::Keyed};
  }

  // Read here (an operation over a parameter bound here is rewritten and folded by identity,
  // "scopes::SubstituteCompId"); one whose identity does not read so is keyed from its written arguments.
  auto const *const named = HeaderOf(written).Kind == TypeKey::Tag::Inst
    ? scope.FindTypeSymbolById(written)
    : nullptr;
  const auto read = named != nullptr and named->Kind == TypeKind::Cls and named->Alias == nullptr
    and not named->IsConcrete
    ? scope.ReadIn(written)
    : nullptr;
  if (read != nullptr) {
    out.PushSpliced(*read);
    return {.How = StampKeying::Keyed};
  }
  // Not an alias: the symbol its stamp names here - a parameter's binding, a class, a made instance. One naming an
  // instance not made yet finds nothing, so it is looked up by name, then keyed from its arguments ("KeyUnmade").
  if (named == nullptr or named->Alias == nullptr) {
    auto const *const sym = scope.FindBoundTypeSymbolById(written);
    if (sym != nullptr) { return {.How = StampKeying::Symbol, .Sym = sym}; }
    if (const auto held = scope.HeldBackIdOf(t); held != nullptr) {
      out.PushSpliced(*held);
      return {.How = StampKeying::Keyed};
    }
    return {.How = StampKeying::ByName};
  }
  if (not DoesTypeIdNameAnyGnParams(written)) {
    KeyAliasTarget(out, scope, *named, Nullopt);
    return {.How = StampKeying::Keyed};
  }

  // An open instantiation of an alias stands for its target ("TypeSymbol::AliasTargetId"), recorded in the same
  // terms as its arguments: that target read here.
  if (const auto target = named->AliasTargetId(); target != nullptr and HeaderOf(target).IsInstance()) {
    if (const auto target_read = scope.ReadIn(target); target_read != nullptr) {
      out.PushSpliced(*target_read);
      return {.How = StampKeying::Keyed};
    }
  }
  return {.How = StampKeying::OpenAlias};
}

auto spp::analyse::scopes::KeyUnmade(
  TypeKey &out, Scope const &scope, TypeAst const &t) -> bool {
  auto const &written_args = *t.LastTypePart()->GnArgGroup;
  auto const *head = scope.FindHeadSymbol(t);

  // A "use" passes its arguments straight to what it names, so it is followed to that first: a class, or a "type"
  // alias ("use ..::SizedIntegerSigned" names the alias "SizedIntegerSigned[cmp w]").
  auto const *const named = head != nullptr ? head->UseTarget() : nullptr;
  if (named != nullptr and named->Alias != nullptr and not named->Alias->IsFromUseStmt) {
    // A "type" alias: its target ("TypeSymbol::AliasTargetId"), its parameters bound to the arguments.
    const auto keying = spp::utils::functions::ScopedInsert(keying_aliases, named);
    auto const &alias = *named->Alias;
    if (keying.Inserted() and alias.Params != nullptr and alias.WrittenIn != nullptr) {
      const auto recorded = spp::analyse::utils::type_resolution::RecordedArgsFor(
        written_args, *alias.Params, scope, *alias.WrittenIn);
      if (not recorded.empty()) {
        if (const auto id = named->AliasTargetId(scope.ArgsIdOf(recorded, FromPtr(alias.Params.get()))); id !=
          nullptr) {
          out.PushSpliced(*id);
          return true;
        }
      }
    }
  }

  // A class, as its template and its arguments.
  if (named != nullptr and named != head and named->Alias == nullptr) { head = named; }
  if (head == nullptr or head->Alias != nullptr or head->Type == nullptr or head->InstanceOf != nullptr) {
    return false;
  }
  const auto recorded = spp::analyse::utils::type_resolution::RecordedArgsFor(
    written_args, *head->Type->GnParamGroup, scope, *head->LinkedScope);
  if (recorded.empty()) { return false; }
  out.PushSpliced(*scope.InstanceIdOf(*head, recorded));
  return true;
}

auto spp::analyse::scopes::KeyBinding(
  TypeKey &out, TypeSymbol const &sym, Opt<TypeAst const&> t) -> TypeSymbol const* {
  using namespace spp::analyse::scopes;
  using spp::asts::ConventionTag;
  using Tag = TypeKey::Tag;

  // A type pack's binding is its list.
  if (sym.BoundTypeId != nullptr and IsPackTypeId(sym.BoundTypeId)) {
    out.PushSpliced(*sym.BoundTypeId);
    return nullptr;
  }

  // Held as the binding holds it ("T" bound to "&mut Str" is "&mut Str"), as "TypeRef::Of" reads it, unless written
  // with a convention of its own.
  const auto held = sym.HeldConvention();
  if (held != ConventionTag::MOV and (not t.has_value() or t->GetConvention() == nullptr)) {
    out.Push(Tag::Conv, static_cast<std::uint64_t>(held));
  }

  auto const *const bound = sym.AsBound();
  if (bound == &sym) {
    // Bound to "Self" ("Rhs=Self"): "Self", as reading the parameter means here.
    if (sym.IsBoundToSelf()) {
      out.Push(Tag::TypeParam, 0);
      return nullptr;
    }
    // Every other binding links to what it binds (an instance's argument is a symbol, a parameter or "Self"). One
    // linking to nothing had a key of its own once ("TypeBound": the parameter and its spelling); no compile
    // reached it (counted over std and the suite, 2026-11-05), so it is a bug here.
    Ice(std::format("the binding \"{}\" of parameter {} links to nothing", sym.Name->ToView(), sym.BindsParamId));
  }
  return bound;
}

SPP_ATTR_HOT auto spp::analyse::scopes::RawTypeKey(
  Opt<TypeAst const&> t, Opt<TypeSymbol const&> given, Scope const &scope) -> TypeKey {
  auto out = TypeKey();

  if (t.has_value()) {
    // If a convention is present, push it into the key. Only
    // used for & and &mut.
    if (const auto conv = t->GetConvention(); conv != nullptr) {
      out.Push(TypeKey::Tag::Conv, static_cast<std::uint64_t>(conv->Tag()));
    }

    // If the type is the "Self" type, push parameter 0 into
    // the key, and return because there will not be any more.
    if (t->IsSelfType()) {
      out.Push(TypeKey::Tag::TypeParam, 0);
      return out;
    }
  }

  const auto stamped = t.has_value() ? KeyStamped(out, scope, *t) : StampedKey{.How = StampKeying::ByName};
  if (stamped.How == StampKeying::Keyed) { return out; }

  // Anything else is what it resolves to here: the symbol given, else the one its stamp names, else found by name
  // (an unstamped type, or one naming an instance not made yet). A parameter's binding answers what the binding
  // links, which for one still waiting on an alias's target is only that target's template.
  auto const *sym = given.has_value() ? ToPtr(given) : stamped.Sym;
  if (sym == nullptr and t.has_value() and stamped.How == StampKeying::ByName) { sym = scope.FindTypeSymbol(t); }
  if (sym == nullptr and t.has_value() and not t->LastTypePart()->GnArgGroup->Args.empty()
    and KeyUnmade(out, scope, *t)) { return out; }
  if (sym == nullptr) {
    out.PushText(TypeKey::Tag::Unresolved, t->ToString());
    return out;
  }

  // A "use" of a template named bare is that template named bare (not its target over the parameters the "use" took
  // from it, "Foo[A=A]"): not a type yet, its arguments filled where it is analysed, as "KeyUnmade" follows a "use".
  if (sym->IsImport() and (not t.has_value() or t->LastTypePart()->GnArgGroup->Args.empty())) {
    if (auto const *const target = sym->UseTarget(); target->IsBareTemplate()) {
      out.PushSymbol(*target);
      return out;
    }
  }

  // A type resolved to "sym": an alias as its target, a binding as what it is bound to, a parameter by its
  // identity, "Self" as parameter 0, a made instantiation as the identity it was filed under ("Scope::InstanceIdOf"),
  // anything else by its address.
  if (sym->Alias != nullptr and sym->Alias->Resolved != nullptr) {
    KeyAliasTarget(out, scope, *sym, FromPtr(sym->Alias->Resolved.get()));
    return out;
  }
  if (sym->Kind == TypeKind::GnTypeArg) {
    sym = KeyBinding(out, *sym, t);
    if (sym == nullptr) { return out; }
  }
  if (sym->Kind == TypeKind::GnTypeParam) {
    out.Push(TypeKey::Tag::TypeParam, static_cast<std::uint64_t>(sym->OwnParamId));
  }
  else if (sym->Kind == TypeKind::Self) { out.Push(TypeKey::Tag::TypeParam, 0); }
  else if (sym->Kind == TypeKind::Cls and sym->InstanceOf != nullptr) { out.PushSpliced(*sym->Id); }
  else { out.PushSymbol(*sym); }
  return out;
}

SPP_MOD_BEGIN
/// [CHECKED]
auto spp::analyse::scopes::Scope::ArgsIdOf(
  const Span<Unique<GenericArgumentAst> const> args,
  Opt<GenericParameterGroupAst const&> params) const -> TypeId {
  // Start with an empty instance key. This will get built upon
  // as the generics are considered.
  auto key = TypeKey();

  // Each argument is keyed by the parameter it is for ("ParamId"): a keyword by the identity its name carries (a
  // parameter's own name, "FromParams", or a variadic pack's, "GnPackParamId"), else by the parameter of that name in
  // "params", the group it is written against ("Self" records parameter 0); a positional argument by the parameter it
  // binds ("ParamsBoundByArgs"). A pack's elements (the positionals its variadic parameter takes) are its list, under
  // that parameter ("PackIdOf", "CompKey::OfPack"), always there, empty or not, so "P[S32]" and the "P[S32]" a solver
  // fills are one; an element that is a bound pack is spliced in. Anything past the parameters stays positional.
  // A keyword naming no parameter is rejected before anything is keyed (E46), so reaching one here is a bug. A comp argument is its value's identity: folded where closed, its parameters by identity where not.
  const auto targets = params.has_value()
    ? utils::type_resolution::ParamsBoundByArgs(args, params->Params)
    : Vec<GenericParameterAst*>();
  // The parameter a keyword names: the one its name records ("Self", 0, included), else the one of that name in
  // "params"; none for a name that is no parameter.
  const auto param_named = [params](TypeIdentifierAst const &name) -> Opt<std::uint64_t> {
    if (const auto pid = TypeParamIdOf(name.StampedTypeId()); pid.has_value()) { return pid; }
    return params.has_value() ? params->ParamIdNamed(name.NameId()) : Nullopt;
  };

  auto const *const pack = params.has_value() and params->GetVariadicParam() != nullptr
    and params->GetVariadicParam()->ParamId() != 0
    ? params->GetVariadicParam()
    : nullptr;
  auto const *const type_pack = pack != nullptr and pack->IsTypeParam() ? pack : nullptr;
  auto const *const comp_pack = pack != nullptr and pack->IsCompParam() ? pack : nullptr;
  auto pack_elems = Vec<TypeAst const*>();
  auto comp_pack_elems = Vec<CompId>();

  for (auto i = 0uz; i < args.size(); ++i) {
    auto const *const arg = args[i].get();
    const auto param = arg->KeywordName() == nullptr and i < targets.size() ? targets[i] : nullptr;

    // An element of the type pack: gathered into its list, keyed below.
    if (type_pack != nullptr and param == type_pack and arg->IsTypeArg()) {
      pack_elems.push_back(arg->TypeVal.get());
      continue;
    }
    if (comp_pack != nullptr and param == comp_pack and arg->IsCompArg()) {
      comp_pack_elems.push_back(CompIdOf(*arg->CompVal.Get()));
      continue;
    }

    // A keyword: the parameter it names, "Self" as 0.
    if (arg->KeywordName() != nullptr) {
      auto const &name = *arg->KeywordName()->As<TypeIdentifierAst>();
      if (const auto id = param_named(name); id.has_value()) { key.Push(TypeKey::Tag::Arg, *id); }
      else { Ice(name, *this, "generic argument names no parameter"); }
    }

    // A positional argument binding a parameter (not a pack, whose
    // elements stay positional): that parameter, declared (stage 2)
    // before anything is keyed.
    else if (param != nullptr and not param->IsVariadic()) {
      if (param->ParamId() == 0) { Ice(*param, *this, "generic parameter keyed before it is declared"); }
      key.Push(TypeKey::Tag::Arg, param->ParamId());
    }

    // Otherwise we have a genuinely positional argument, so push
    // the index.
    else {
      key.Push(TypeKey::Tag::Pos, i);
    }

    // Once the name has been pushed into the key, we push the
    // type or comp value in afterwards. Note the asymmetric calls
    // below, because types can be unresolved but still need keying.
    if (arg->IsTypeArg()) { key.PushTypePart(PartialTypeIdOf(*arg->TypeVal)); }
    if (arg->IsCompArg()) { key.PushCompPart(CompIdOf(*arg->CompVal.Get())); }
  }

  // The type pack's list, after the parameters before it.
  if (type_pack != nullptr) {
    key.Push(TypeKey::Tag::Arg, type_pack->ParamId());
    key.PushTypePart(PackIdOfElements(pack_elems));
  }
  if (comp_pack != nullptr) {
    key.Push(TypeKey::Tag::Arg, comp_pack->ParamId());
    key.PushCompPart(CompPackIdOf(comp_pack_elems));
  }

  // Finally, intern the instance key into a type id, which is the
  // final interned value for the "args id of".
  return InternTypeKey(std::move(key));
}

auto spp::analyse::scopes::Scope::PackIdOfElements(
  Vec<TypeAst const*> const &elems) const -> TypeId {
  auto ids = Vec<TypeId>();
  for (auto const *elem : elems) {
    const auto id = PartialTypeIdOf(*elem);
    if (IsPackTypeId(id)) { ids.append_range(HeaderOf(id).PackElements); }
    else { ids.push_back(id); }
  }
  return PackIdOf(ids);
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::InstanceIdOf(
  TypeSymbol const &named, const Span<Unique<GenericArgumentAst> const> args,
  Opt<GenericParameterGroupAst const&> params) const -> TypeId {
  // Keyed under the template its instances are filed under: through
  // a "use" of a class, that class, so the instance has one identity
  // whichever name reached it ("TypeSymbol::InstanceTemplate").
  auto const &head = *named.InstanceTemplate();

  // Each argument keyed by the parameter it is for, of the template
  // it is filed under unless the caller names the group. A variant
  // ("Var") is one too: its members are its pack's elements, put in
  // their one order as it is keyed ("InstanceIdOfArgs"); a pack named
  // among them ("Var[Variants]" in its own block) stands for all of
  // them, or is its list where it is bound.
  return InstanceIdOfArgs(head, ArgsIdOf(args, params.has_value() ? params : FromPtr(head.GnParams())));
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::TypeAstOf(const TypeId id) const -> Shared<TypeAst> {
  using asts::generate::common_types_precompiled::SELF_TYPE;
  if (id == nullptr) { return nullptr; }
  auto const &head = HeaderOf(id);
  const auto bare = BareOf(id);

  auto out = Shared<TypeAst>(nullptr);
  const auto sym = bare->HasSelf or head.IsInstance() ? nullptr : FindTypeSymbolById(bare);
  if (sym != nullptr) { out = sym->FqName(); }
  else {
    switch (head.Kind) {
      // For a type parameter, get the type symbol from the
      // parameter identity. Get the fully qualified type from it,
      // and stamp the id into it. "Self" (0) is the "SELF"
      // precompiled constant.
      case TypeKey::Tag::TypeParam: {
        if (head.TypeParamId == 0) {
          out = AstCloneShared(SELF_TYPE.get());
          break;
        }
        const auto param = FindGnTypeParamById(head.TypeParamId);
        if (param == nullptr) { return nullptr; }
        out = AstCloneShared(param->FqName().get());
        out->LastTypePart()->StampTypeId(bare);
        break;
      }

      // For a generic instantiation, get each generic argument's
      // name, and reconstruct the generic argument's equivalent
      // ast. Attach the group to the template. A type pack's list
      // is spelled as its elements, positionally (a pack is never
      // named, and is last).
      case TypeKey::Tag::Inst: {
        const auto tmpl = head.Symbol();
        auto group = GenericArgumentGroupAst::NewEmpty();
        for (auto const &arg : ArgsOf(head.Args)) {
          if (IsPackTypeId(arg.TypeVal)) {
            for (const auto elem : HeaderOf(arg.TypeVal).PackElements) {
              auto type = TypeAstOf(elem);
              if (type == nullptr) { return nullptr; }
              group->Args.emplace_back(GenericArgumentAst::NewType(nullptr, std::move(type)));
            }
            continue;
          }
          if (IsPackCompId(arg.CompVal)) {
            for (const auto elem : arg.CompVal->Kids) {
              auto value = CompAstOf(elem);
              if (value == nullptr) { return nullptr; }
              group->Args.emplace_back(GenericArgumentAst::NewComp(nullptr, std::move(value)));
            }
            continue;
          }
          // Named by its parameter's identity as well as spelled,
          // so what reads it back finds the parameter by identity.
          auto name = arg.Named
            ? TypeIdentifierAst::FromString(ParamNameOf(arg.Slot))
            : nullptr;
          if (name != nullptr) { name->StampTypeId(ParamTypeId(arg.Slot)); }
          if (arg.TypeVal != nullptr) {
            auto type = TypeAstOf(arg.TypeVal);
            if (type == nullptr) { return nullptr; }
            group->Args.emplace_back(GenericArgumentAst::NewType(std::move(name), std::move(type)));
            continue;
          }
          auto value = CompAstOf(arg.CompVal);
          if (value == nullptr) { return nullptr; }
          group->Args.emplace_back(GenericArgumentAst::NewComp(std::move(name), std::move(value)));
        }

        auto head = tmpl->Alias != nullptr ? AstCloneShared(tmpl->Name.get()) : tmpl->FqName()->WithoutGns();
        out = head->WithGns(std::move(group));
        out->LastTypePart()->StampTemplateId(NameTypeIdOf(*tmpl));
        if (IsStampableTypeId(bare)) { out->LastTypePart()->StampTypeId(bare); }
        break;
      }

      default:
        Ice(std::format("unhandled type key tag: {}", static_cast<int>(head.Kind)));
    }
  }

  // Apply the convention if required.
  if (out == nullptr or head.Conv == 0) { return out; }
  return out->WithConvention(ConventionAstOf(static_cast<ConventionTag>(head.Conv)));
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::PartialTypeIdOf(TypeAst const &type) const -> TypeId {
  // Convert the type into an instance key, and then intern that
  // into the TypeId.
  return InternTypeKey(RawTypeKey(type, Nullopt, *this));
}

auto spp::analyse::scopes::Scope::HeadTypeId() const -> TypeId {
  if (_HeadTypeId != nullptr) { return _HeadTypeId; }
  const auto id = AstNode != nullptr ? TypeIdOf(*asts::AstName(*AstNode)) : nullptr;
  if (id != nullptr and not id->HasUnresolved and not id->HasUnevaluated) { _HeadTypeId = id; }
  return id;
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::TypeIdOf(TypeAst const &type) const -> TypeId {
  // Convert the type into an instance key. If the type is fully
  // resolved, intern it into the TypeId, otherwise return nullptr.
  auto key = RawTypeKey(type, Nullopt, *this);
  return key.HasUnresolved ? nullptr : SettledTypeId(InternTypeKey(std::move(key)));
}

/// [CHECKED]
auto spp::analyse::scopes::Scope::TypeIdOfSymbol(TypeSymbol const &sym) const -> TypeId {
  // A binding's identity was keyed where it was made ("BoundTypeId"), as a
  // comp binding's is ("CompIdOfSymbol"). Anything else is keyed here.
  if (sym.BoundTypeId != nullptr) { return sym.BoundTypeId; }
  auto key = RawTypeKey(Nullopt, sym, *this);
  return key.HasUnresolved ? nullptr : SettledTypeId(InternTypeKey(std::move(key)));
}

SPP_MOD_END
