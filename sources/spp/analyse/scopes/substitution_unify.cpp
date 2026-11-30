module;
#include <spp/macros.hpp>

module spp.analyse.scopes.substitution;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.type_compare;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.type_ast;
import spp.utils.ice;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);

namespace spp::analyse::scopes {
  namespace sc = spp::analyse::scopes;
  using spp::asts::ConventionTag;

  namespace {
    /// What every step of one unification reads: the two sides'
    /// scopes, the bindings made so far, and what is checked.
    struct Ctx {
      Scope const &Given;
      Scope const &Declared;
      GenericSubst &Bindings;
      bool CheckVariant;
      bool CheckConstraints;
    };
  }

  /// "type_compare::ConventionEq" on a key's convention words (0 is none, a move): the same, or "&mut" given for "&".
  static auto ConventionWordEq(const std::uint64_t given, const std::uint64_t declared) -> bool;

  /// A type parameter binds "given", the same type each time it is named ("Pair[T, T]"), and, where asked, one its
  /// constraints allow (one that names no type has nothing to check). Bound even when they do not: the match fails,
  /// but what it bound is still read ("GenericSolver::_Match" on a bare parameter, whose constraints are reported
  /// later, once everything is bound).
  static auto BindType(const std::uint64_t param_id, const sc::TypeId given, Ctx &ctx) -> bool;

  /// "BindType" for a comp parameter: the same value each time it is named ("P2[n, n]"). A comp pack is bound to its
  /// list, and nothing else. Its constraint is checked once the match is whole ("CompBindingsMeetConstraints"), as an
  /// atom can name any parameter of its group.
  static auto BindComp(const std::uint64_t param_id, const sc::CompId given, sc::GenericSubst &bindings) -> bool;

  /// The variadic type parameter a declared argument is, if it is one: a pack the rest is gathered into.
  static auto TypePackParamOf(sc::TypeId declared) -> std::uint64_t;

  /// "TypePackParamOf" for a comp value.
  static auto CompPackParamOf(sc::CompId declared) -> std::uint64_t;

  /// The arguments of two instances of one template: each declared one against the given one for the same parameter
  /// (a pack's list against the given list, "UnifyType", "UnifyCompIds"), or at the same position. A bare template
  /// given ("Vec" in its own body) stands for its own parameters.
  static auto UnifyArgs(
    sc::TypeKeyHeader const &given, sc::TypeKeyHeader const &declared, sc::TypeSymbol const &tmpl, Ctx &ctx) -> bool;

  static auto UnifyType(sc::TypeId given, sc::TypeId declared, Ctx &ctx) -> bool;

  /// "UnifyTypeIds" for a comp value: a comp parameter binds
  /// the value opposite it, a pack matches element by element
  /// (a trailing variadic parameter taking the rest), and
  /// anything else is the same value by identity.
  static auto UnifyCompIds(
    const scopes::CompId given,
    const scopes::CompId declared,
    scopes::GenericSubst &bindings)
    -> bool;
}

auto spp::analyse::scopes::ConventionWordEq(const std::uint64_t given, const std::uint64_t declared) -> bool {
  const auto g = static_cast<ConventionTag>(given);
  const auto d = static_cast<ConventionTag>(declared);
  if (g == d) { return true; }
  if (g == ConventionTag::MOV or d == ConventionTag::MOV) { return false; }
  return not(g == ConventionTag::MUT and d == ConventionTag::REF);
}

auto spp::analyse::scopes::BindType(const std::uint64_t param_id, const sc::TypeId given, Ctx &ctx) -> bool {
  // Nothing that does not key can be bound. A type pack is bound to its list, and nothing else.
  if (given == nullptr) { return false; }
  for (auto const &[p, bound] : ctx.Bindings.TypeParams) { if (p == param_id) { return bound == given; } }
  auto const *const param = sc::FindGnTypeParamById(param_id);
  if (param != nullptr and param->IsVariadic != sc::IsPackTypeId(given)) { return false; }
  ctx.Bindings.TypeParams.emplace_back(param_id, given);
  if (not ctx.CheckConstraints or param == nullptr or param->TypeConstraints.empty()) { return true; }

  // A pack's constraints hold for each of its elements: an empty pack has none to check.
  // Read as "OfForConstraints": one naming "Self" ("Ord[Rhs=Self]") or a template over its own parameters is checked
  // too, where "Of" gives no type and every constraint would hold.
  const auto holds = [&](const sc::TypeId type) {
    const auto ref = sc::TypeRef::OfForConstraints(type, ctx.Given);
    return ref.Symbol == nullptr or spp::analyse::utils::type_compare::UnmetConstraint(
      param->TypeConstraints, ref, false, ctx.Declared, ctx.Given) == nullptr;
  };
  if (not param->IsVariadic) { return holds(given); }
  return genex::all_of(sc::HeaderOf(given).PackElements, holds);
}

auto spp::analyse::scopes::BindComp(const std::uint64_t param_id, const sc::CompId given, sc::GenericSubst &bindings) -> bool {
  for (auto const &[p, bound] : bindings.CompParams) { if (p == param_id) { return bound == given; } }
  auto const *const param = sc::FindGnCompParamById(param_id);
  if (param != nullptr and param->IsVariadic != sc::IsPackCompId(given)) { return false; }
  bindings.CompParams.emplace_back(param_id, given);
  return true;
}

auto spp::analyse::scopes::CompBindingsMeetConstraints(
  sc::GenericSubst const &bindings) -> bool {
  using spp::analyse::utils::comp_constraints::AtomVerdict;
  using spp::analyse::utils::comp_constraints::JudgeAtom;
  const auto atoms_met = [](sc::VariableSymbol const &param, sc::GenericSubst const &with) {
    return genex::none_of(*param.CompConstraints, [&](auto const &atom) {
      return JudgeAtom(sc::SubstituteCompId(atom.Id, with)) == AtomVerdict::Unmet;
    });
  };
  for (auto const &[param_id, value] : bindings.CompParams) {
    auto const *const param = sc::FindGnCompParamById(param_id);
    if (param == nullptr or param->CompConstraints == nullptr or param->CompConstraints->empty()) { continue; }
    if (not param->IsVariadic) {
      if (not atoms_met(*param, bindings)) { return false; }
      continue;
    }

    // A pack's constraint holds per element, the pack bound to each in turn ("FindUnmetCompConstraint").
    if (value == nullptr) { continue; }
    const auto elements = sc::IsPackCompId(value) ? value->Kids : Vec<sc::CompId>{value};
    for (const auto element : elements) {
      auto with = bindings;
      std::erase_if(with.CompParams, [&](auto const &binding) { return binding.first == param_id; });
      with.CompParams.emplace_back(param_id, element);
      if (not atoms_met(*param, with)) { return false; }
    }
  }
  return true;
}

auto spp::analyse::scopes::TypePackParamOf(sc::TypeId declared) -> std::uint64_t {
  if (declared == nullptr) { return 0; }
  auto const &head = sc::HeaderOf(declared);
  if (head.Kind != sc::TypeKey::Tag::TypeParam or head.Conv != 0 or head.TypeParamId == 0) { return 0; }
  auto const *const param = sc::FindGnTypeParamById(head.TypeParamId);
  return param != nullptr and param->IsVariadic ? head.TypeParamId : 0;
}

auto spp::analyse::scopes::CompPackParamOf(sc::CompId declared) -> std::uint64_t {
  if (declared == nullptr or declared->Kind != sc::CompKey::Part::Param) { return 0; }
  auto const *const param = sc::FindGnCompParamById(declared->ParamId);
  return param != nullptr and param->IsVariadic ? declared->ParamId : 0;
}

auto spp::analyse::scopes::UnifyArgs(
  sc::TypeKeyHeader const &given, sc::TypeKeyHeader const &declared, sc::TypeSymbol const &tmpl, Ctx &ctx) -> bool {
  const auto declared_args = sc::ArgsOf(declared.Args);
  const auto bare = given.Kind == sc::TypeKey::Tag::Symbol;
  const auto given_args = sc::ArgsOf(bare ? nullptr : given.Args);
  const auto is_variadic = tmpl.Type != nullptr and tmpl.Type->GnParamGroup->GetVariadicParam() != nullptr;

  // A pattern with no arguments takes any instance of its class, of a fixed number of parameters.
  if (declared_args.empty()) { return not is_variadic or given_args.empty(); }

  auto positional = 0uz;
  for (auto i = 0uz; i < declared_args.size(); ++i) {
    auto const &d = declared_args[i];

    // For a parameter: the given argument for the same one; a bare template's own parameter is that parameter.
    if (d.Named) {
      if (bare) {
        if (d.TypeVal != nullptr and not UnifyType(sc::ParamTypeId(d.Slot), d.TypeVal, ctx)) { return false; }
        if (d.CompVal != nullptr and not spp::analyse::scopes::UnifyCompIds(
          sc::ParamCompId(d.Slot), d.CompVal, ctx.Bindings)) { return false; }
        continue;
      }
      const auto g = sc::FindArgOf(given.Args, d.Slot);
      if (not g.has_value()) { return false; }
      if (d.TypeVal != nullptr and (g->TypeVal == nullptr or not UnifyType(g->TypeVal, d.TypeVal, ctx))) { return false; }
      if (d.CompVal != nullptr and (g->CompVal == nullptr or not spp::analyse::scopes::UnifyCompIds(
        g->CompVal, d.CompVal, ctx.Bindings))) { return false; }
      continue;
    }

    // By position: the given positional arguments in order. A trailing pack takes the rest.
    auto rest = spp::Vec<sc::TypeIdArg>();
    for (auto j = 0uz; j < given_args.size(); ++j) {
      if (given_args[j].Named) { continue; }
      rest.push_back(given_args[j]);
    }
    const auto last = i + 1 == declared_args.size();
    if (positional >= rest.size()) { return false; }
    auto const &g = rest[positional++];
    if (d.TypeVal != nullptr and (g.TypeVal == nullptr or not UnifyType(g.TypeVal, d.TypeVal, ctx))) { return false; }
    if (d.CompVal != nullptr and (g.CompVal == nullptr or not spp::analyse::scopes::UnifyCompIds(
      g.CompVal, d.CompVal, ctx.Bindings))) { return false; }
    if (last and is_variadic and positional != rest.size()) { return false; }
  }
  return true;
}

auto spp::analyse::scopes::UnifyType(sc::TypeId given, sc::TypeId declared, Ctx &ctx) -> bool {
  if (given == nullptr or declared == nullptr) { return false; }
  auto const &d = sc::HeaderOf(declared);

  // A parameter of the pattern binds what is opposite it: as given ("T" opposite "&Str" is "&Str"), or, written with
  // a convention ("&T"), what that convention is over ("&T" opposite "&Str" is "Str"). "Self" (0) is not one: it is
  // the enclosing type, which the pattern does not bind.
  if (d.Kind == sc::TypeKey::Tag::TypeParam and d.TypeParamId != 0) {
    if (d.Conv == 0) { return BindType(d.TypeParamId, given, ctx); }
    return ConventionWordEq(sc::HeaderOf(given).Conv, d.Conv) and BindType(d.TypeParamId, sc::BareOf(given), ctx);
  }

  // The same type fits itself ("Self" opposite "Self", a closed type opposite itself); one naming parameters is
  // still walked, so each binds itself.
  if (given == declared and not sc::DoesTypeIdNameAnyGnParams(declared)) { return true; }
  auto const &g = sc::HeaderOf(given);
  if (not ConventionWordEq(g.Conv, d.Conv)) { return false; }

  // Two type packs' lists element by element; a trailing pack of the pattern's ("Tup[A, Ts]") takes the rest as its
  // list, as a comp pack does ("UnifyCompIds").
  if (d.Kind == sc::TypeKey::Tag::Pack) {
    if (g.Kind != sc::TypeKey::Tag::Pack) { return false; }
    auto const &de = d.PackElements;
    auto const &ge = g.PackElements;
    const auto pack = de.empty() ? 0 : TypePackParamOf(de.back());
    const auto fixed = pack != 0 ? de.size() - 1 : de.size();
    if (pack != 0 ? ge.size() < fixed : ge.size() != fixed) { return false; }
    for (auto i = 0uz; i < fixed; ++i) { if (not UnifyType(ge[i], de[i], ctx)) { return false; } }
    if (pack == 0) { return true; }
    return BindType(pack, sc::PackIdOf(spp::Vec<sc::TypeId>(ge.begin() + static_cast<std::ptrdiff_t>(fixed), ge.end())), ctx);
  }

  // A variant pattern takes any of its members. Not when a pack is among them and the given type is a variant too:
  // the pack takes the members the others leave ("Bool or Rest" given "S32 or Bool" binds "Rest" to "S32"), as
  // the two are matched whole below, rather than the whole given variant as one member.
  const auto pattern_has_pack = d.Kind == sc::TypeKey::Tag::Variant
    and genex::any_of(d.VariantMembers, [](const sc::TypeId m) { return TypePackParamOf(m) != 0; });
  if (ctx.CheckVariant and d.Kind == sc::TypeKey::Tag::Variant
    and not (pattern_has_pack and g.Kind == sc::TypeKey::Tag::Variant)) {
    for (const auto member : d.VariantMembers) {
      auto saved = ctx.Bindings;
      if (UnifyType(sc::BareOf(given), member, ctx)) { return true; }
      ctx.Bindings = std::move(saved);
    }
  }

  // Otherwise the same class, its arguments matched.
  auto const *const g_sym = g.Symbol();
  auto const *const d_sym = d.Symbol();
  if (g_sym == nullptr or d_sym == nullptr or g_sym->Type != d_sym->Type) { return false; }
  if (d.Kind == sc::TypeKey::Tag::Variant and g.Kind == sc::TypeKey::Tag::Variant) {
    // A pack among the pattern's members ("Var[Variants]", "Var[None, Rest]") takes the members the others leave, as
    // its list in their canonical order: members are a set, so each other one takes whichever given member fits it.
    const auto pack = genex::find_if(d.VariantMembers, [](const sc::TypeId m) { return TypePackParamOf(m) != 0; });
    if (pack != d.VariantMembers.end()) {
      auto used = spp::Vec<bool>(g.VariantMembers.size(), false);
      for (const auto member : d.VariantMembers) {
        if (member == *pack) { continue; }
        auto found = false;
        for (auto i = 0uz; i < g.VariantMembers.size() and not found; ++i) {
          if (used[i]) { continue; }
          auto saved = ctx.Bindings;
          if (UnifyType(g.VariantMembers[i], member, ctx)) { used[i] = found = true; }
          else { ctx.Bindings = std::move(saved); }
        }
        if (not found) { return false; }
      }
      auto rest = spp::Vec<sc::TypeId>();
      for (auto i = 0uz; i < g.VariantMembers.size(); ++i) {
        if (not used[i]) { rest.push_back(g.VariantMembers[i]); }
      }
      return BindType(TypePackParamOf(*pack), sc::PackIdOf(rest), ctx);
    }
    if (g.VariantMembers.size() != d.VariantMembers.size()) { return false; }
    for (auto i = 0uz; i < d.VariantMembers.size(); ++i) {
      if (not UnifyType(g.VariantMembers[i], d.VariantMembers[i], ctx)) { return false; }
    }
    return true;
  }
  return UnifyArgs(g, d, *d_sym, ctx);
}

auto spp::analyse::scopes::UnifyCompIds(
  const scopes::CompId given,
  const scopes::CompId declared,
  scopes::GenericSubst &bindings)
  -> bool {
  if (given == nullptr or declared == nullptr) { return false; }
  if (declared->Kind == scopes::CompKey::Part::Param) { return BindComp(declared->ParamId, given, bindings); }

  // Two comp packs' lists (or two tuples, or two arrays) element by element; a
  // trailing variadic parameter of the pattern takes the rest of a list as its
  // own.
  const auto both = [&](const scopes::CompKey::Part kind) { return declared->Kind == kind and given->Kind == kind; };
  if (both(scopes::CompKey::Part::Tuple) or both(scopes::CompKey::Part::Array)) {
    if (declared->Kids.size() != given->Kids.size()) { return false; }
    for (auto i = 0uz; i < declared->Kids.size(); ++i) {
      if (not UnifyCompIds(given->Kids[i], declared->Kids[i], bindings)) { return false; }
    }
    return true;
  }
  if (both(scopes::CompKey::Part::Pack)) {
    auto const &d = declared->Kids;
    auto const &g = given->Kids;
    const auto pack = d.empty() ? 0 : CompPackParamOf(d.back());
    const auto fixed = pack != 0 ? d.size() - 1 : d.size();
    if (pack != 0 ? g.size() < fixed : g.size() != fixed) { return false; }
    for (auto i = 0uz; i < fixed; ++i) { if (not UnifyCompIds(g[i], d[i], bindings)) { return false; } }
    if (pack == 0) { return true; }
    auto rest = spp::Vec<scopes::CompKey const*>(g.begin() + static_cast<std::ptrdiff_t>(fixed), g.end());
    return BindComp(pack, scopes::InternCompKey(scopes::CompKey::OfPack(std::move(rest))), bindings);
  }
  return given == declared;
}

auto spp::analyse::scopes::UnifyTypeIds(
  const scopes::TypeId given,
  const scopes::TypeId declared,
  Scope const &given_scope,
  Scope const &declared_scope,
  scopes::GenericSubst &bindings,
  const bool check_variant,
  const bool check_constraints)
  -> bool {
  auto ctx = Ctx{
    .Given = given_scope, .Declared = declared_scope, .Bindings = bindings, .CheckVariant = check_variant,
    .CheckConstraints = check_constraints
  };
  return UnifyType(given, declared, ctx) and (not check_constraints or CompBindingsMeetConstraints(bindings));
}

auto spp::analyse::scopes::PatternsOverlap(
  const scopes::TypeId a, Scope const &a_scope, const scopes::TypeId b, Scope const &b_scope,
  const bool check_constraints)
  -> bool {
  auto fwd = GenericSubst();
  auto rev = GenericSubst();
  return UnifyTypeIds(a, b, a_scope, b_scope, fwd, false, check_constraints)
    or UnifyTypeIds(b, a, b_scope, a_scope, rev, false, check_constraints);
}
