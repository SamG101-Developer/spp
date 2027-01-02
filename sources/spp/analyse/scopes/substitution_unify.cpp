module;
#include <spp/macros.hpp>

module spp.analyse.scopes.substitution;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.comp_constraints;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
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
    /// What every step of one unification reads: the bindings made
    /// so far, whether variants are checked, and whether constraints
    /// are, read where each side is written.
    struct Ctx {
      GenericSubst &Bindings;
      bool CheckVariant;
      bool CheckConstraints;
      Scope const &Given;
      Scope const &Declared;
    };
  }

  /// A parameter binds "given", the same value each time it is named ("Pair[T, T]", "P2[n, n]"). A pack is bound to
  /// its list, and nothing else. Constraints are checked once the match is whole ("TypeBindingsMeetConstraints",
  /// "CompBindingsMeetConstraints"), as one can name any parameter of its group.
  static auto Bind(std::uint64_t param_id, sc::GnId given, Ctx &ctx) -> bool;

  /// Whether every type parameter "bindings" binds meets its constraints, each read with every binding substituted
  /// in, as "CompBindingsMeetConstraints" reads a comp parameter's: a constraint can name any parameter of its group,
  /// one bound after it ("sup [T: Add[U], U]") included. A pack's hold for each element, the pack bound to each in
  /// turn. The type is read to be used ("TypeRef::FindOrMake"), so made if it is not yet: one that cannot be read
  /// meets nothing. Failing, the bindings are kept: a match that fails is still read ("GenericSolver::_Match" on a
  /// bare parameter, whose constraints are reported later). "settled_only" skips a parameter whose constraints still
  /// name a parameter once read, which a binding made later may settle.
  static auto TypeBindingsMeetConstraints(
    sc::GenericSubst const &bindings, Scope const &given_scope, Scope const &declared_scope,
    bool settled_only = false) -> bool;

  /// Whether the bindings one choice made so far (a variant member) meet the type constraints they settle, so that
  /// one breaking a constraint is undone and the next choice tried. The rest are checked once the match is whole.
  static auto ChoiceMeetsConstraints(Ctx const &ctx) -> bool;

  /// The variadic parameter a declared value is, if it is one: a pack the rest of a list is gathered into.
  static auto PackParamOf(sc::TypeId declared) -> std::uint64_t;
  static auto PackParamOf(sc::CompId declared) -> std::uint64_t;

  /// Two lists element by element (two type packs', two comp packs'): a trailing pack of the pattern's ("Tup[A, Ts]")
  /// takes the rest as its list.
  template <typename Id>
  static auto UnifyList(Vec<Id> const &given, Vec<Id> const &declared, Ctx &ctx) -> bool;

  /// The arguments of two instances of one template: each declared one against the given one for the same parameter
  /// (a pack's list against the given list, "Unify"), or at the same position. A bare template
  /// given ("Vec" in its own body) stands for its own parameters.
  static auto UnifyArgs(
    sc::TypeKeyHeader const &given, sc::TypeKeyHeader const &declared, sc::TypeSymbol const &tmpl, Ctx &ctx) -> bool;

  static auto Unify(sc::TypeId given, sc::TypeId declared, Ctx &ctx) -> bool;

  /// "Unify" for a comp value: a comp parameter binds the value opposite it, a pack, a tuple, an array and an object
  /// match part by part, and anything else is the same value by identity.
  static auto Unify(sc::CompId given, sc::CompId declared, Ctx &ctx) -> bool;
}

auto spp::analyse::scopes::Bind(const std::uint64_t param_id, const sc::GnId given, Ctx &ctx) -> bool {
  // Nothing that does not key can be bound.
  if (not given) { return false; }
  if (const auto bound = ctx.Bindings.Find(param_id)) { return bound == given; }
  auto const *const type_param = given.IsType() ? sc::FindGnTypeParamById(param_id) : nullptr;
  auto const *const comp_param = given.IsComp() ? sc::FindGnCompParamById(param_id) : nullptr;
  if (type_param != nullptr and type_param->IsVariadic != sc::IsPackTypeId(given.Type)) { return false; }
  if (comp_param != nullptr and comp_param->IsVariadic != sc::IsPackCompId(given.Comp)) { return false; }
  ctx.Bindings.Bind(param_id, given);
  return true;
}

auto spp::analyse::scopes::TypeBindingsMeetConstraints(
  sc::GenericSubst const &bindings, Scope const &given_scope, Scope const &declared_scope,
  const bool settled_only) -> bool {
  // Each constraint as the bindings read it: written in the declaring
  // group's terms, so a parameter it names is the one bound opposite it.
  // One the bindings leave as written is read as written.
  const auto read_through = [&](sc::TypeSymbol const &param, sc::GenericSubst const &with) {
    auto out = Vec<Shared<asts::TypeAst>>();
    out.reserve(param.Constraints().size());
    for (auto const &constraint : param.Constraints()) {
      const auto written = declared_scope.TypeIdOf(*constraint);
      const auto read = written != nullptr ? sc::SubstituteTypeId(written, with) : nullptr;
      auto ast = read != nullptr and read != written ? declared_scope.TypeAstOf(read) : nullptr;
      out.emplace_back(ast != nullptr ? std::move(ast) : constraint);
    }
    return out;
  };
  const auto holds = [&](sc::TypeSymbol const &param, const sc::TypeId type, sc::GenericSubst const &with) {
    const auto ref = sc::TypeRef::FindOrMake(type, given_scope);
    return ref.Symbol != nullptr and spp::analyse::utils::type_compare::UnmetConstraint(
      read_through(param, with), ref, false, declared_scope, given_scope) == nullptr;
  };
  const auto settled = [&](sc::TypeSymbol const &param) {
    return genex::all_of(param.Constraints(), [&](auto const &constraint) {
      const auto written = declared_scope.TypeIdOf(*constraint);
      return written != nullptr and not sc::DoesTypeIdNameAnyGnParams(sc::SubstituteTypeId(written, bindings));
    });
  };
  return not bindings.Any([&](const std::uint64_t param_id, const sc::GnId id) {
    if (id.IsComp()) { return false; }
    auto const *const param = sc::FindGnTypeParamById(param_id);
    if (param == nullptr or param->TypeConstraints.empty()) { return false; }
    if (settled_only and not settled(*param)) { return false; }
    if (not param->IsVariadic) { return not holds(*param, id.Type, bindings); }

    // A pack's constraint holds per element, the pack bound to each in turn. One naming the pack ("..Ts: Add[Ts]")
    // holds for every pair: each element with the pack bound to each other ("CheckTypeArgConstraint").
    auto const &elements = sc::HeaderOf(id.Type).PackElements;
    const auto names_pack = genex::any_of(param->Constraints(), [&](auto const &constraint) {
      const auto written = declared_scope.TypeIdOf(*constraint);
      return written != nullptr and sc::ParamsNamedBy(written).Has(param_id);
    });
    return genex::any_of(elements, [&](const sc::TypeId element) {
      if (not names_pack) { return not holds(*param, element, bindings.With(param_id, element)); }
      return genex::any_of(elements, [&](const sc::TypeId other) {
        return not holds(*param, element, bindings.With(param_id, other));
      });
    });
  });
}

auto spp::analyse::scopes::ChoiceMeetsConstraints(Ctx const &ctx) -> bool {
  // Comp constraints are left for the end: an atom naming a parameter not
  // yet bound reads as unmet ("JudgeAtom").
  return not ctx.CheckConstraints or TypeBindingsMeetConstraints(ctx.Bindings, ctx.Given, ctx.Declared, true);
}

auto spp::analyse::scopes::CompBindingsMeetConstraints(
  sc::GenericSubst const &bindings) -> bool {
  using spp::analyse::utils::comp_constraints::AtomVerdict;
  using spp::analyse::utils::comp_constraints::JudgeAtom;
  const auto atoms_met = [](sc::VariableSymbol const &param, sc::GenericSubst const &with) {
    return genex::none_of(param.Constraints(), [&](auto const &atom) {
      return JudgeAtom(sc::SubstituteCompId(atom.Id, with)) == AtomVerdict::Unmet;
    });
  };
  return not bindings.Any([&](const std::uint64_t param_id, const sc::GnId id) {
    if (not id.IsComp()) { return false; }
    auto const *const param = sc::FindGnCompParamById(param_id);
    if (param == nullptr or param->Constraints().empty()) { return false; }
    if (not param->IsVariadic) { return not atoms_met(*param, bindings); }

    // A pack's constraint holds per element, the pack bound to each in turn ("FindUnmetCompConstraint").
    const auto value = id.Comp;
    const auto elements = sc::IsPackCompId(value) ? value->Kids : Vec<sc::CompId>{value};
    return genex::any_of(elements, [&](const sc::CompId element) {
      return not atoms_met(*param, bindings.With(param_id, element));
    });
  });
}

auto spp::analyse::scopes::PackParamOf(sc::TypeId declared) -> std::uint64_t {
  if (declared == nullptr) { return 0; }
  auto const &head = sc::HeaderOf(declared);
  if (head.Kind != sc::TypeKey::Tag::TypeParam or head.Conv != 0 or head.TypeParamId == 0) { return 0; }
  auto const *const param = sc::FindGnTypeParamById(head.TypeParamId);
  return param != nullptr and param->IsVariadic ? head.TypeParamId : 0;
}

auto spp::analyse::scopes::PackParamOf(sc::CompId declared) -> std::uint64_t {
  if (declared == nullptr or declared->Kind != sc::CompKey::Part::Param) { return 0; }
  auto const *const param = sc::FindGnCompParamById(declared->ParamId);
  return param != nullptr and param->IsVariadic ? declared->ParamId : 0;
}

template <typename Id>
auto spp::analyse::scopes::UnifyList(Vec<Id> const &given, Vec<Id> const &declared, Ctx &ctx) -> bool {
  const auto pack = declared.empty() ? 0 : PackParamOf(declared.back());
  const auto fixed = pack != 0 ? declared.size() - 1 : declared.size();
  if (pack != 0 ? given.size() < fixed : given.size() != fixed) { return false; }
  for (auto i = 0uz; i < fixed; ++i) { if (not Unify(given[i], declared[i], ctx)) { return false; } }
  if (pack == 0) { return true; }
  const auto rest = Vec<Id>(given.begin() + static_cast<std::ptrdiff_t>(fixed), given.end());
  if constexpr (std::same_as<Id, sc::TypeId>) { return Bind(pack, sc::PackIdOf(rest), ctx); }
  else { return Bind(pack, sc::CompPackIdOf(rest), ctx); }
}

auto spp::analyse::scopes::UnifyArgs(
  sc::TypeKeyHeader const &given, sc::TypeKeyHeader const &declared, sc::TypeSymbol const &tmpl, Ctx &ctx) -> bool {
  const auto declared_args = sc::ArgsOf(declared.Args);
  const auto bare = given.Kind == sc::TypeKey::Tag::Symbol;
  const auto given_args = sc::ArgsOf(bare ? nullptr : given.Args);
  const auto is_variadic = tmpl.Type != nullptr and tmpl.Type->GnParamGroup->GetVariadicParam() != nullptr;

  // A pattern with no arguments takes any instance of its class, of a fixed number of parameters.
  if (declared_args.empty()) { return not is_variadic or given_args.empty(); }

  // Each declared value against the given one; a value the pattern does not declare is not matched.
  const auto unify_arg = [&](sc::TypeIdArg const &g, sc::TypeIdArg const &d) {
    return (d.TypeVal == nullptr or (g.TypeVal != nullptr and Unify(g.TypeVal, d.TypeVal, ctx)))
      and (d.CompVal == nullptr or (g.CompVal != nullptr and Unify(g.CompVal, d.CompVal, ctx)));
  };
  auto given_positional = spp::Vec<sc::TypeIdArg>();
  for (auto const &g : given_args) { if (not g.Named) { given_positional.push_back(g); } }

  auto positional = 0uz;
  for (auto i = 0uz; i < declared_args.size(); ++i) {
    auto const &d = declared_args[i];

    // For a parameter: the given argument for the same one; a bare template's own parameter is that parameter.
    if (d.Named) {
      if (bare) {
        const auto own = sc::TypeIdArg{
          .TypeVal = d.TypeVal != nullptr ? sc::ParamTypeId(d.Slot) : nullptr,
          .CompVal = d.CompVal != nullptr ? sc::ParamCompId(d.Slot) : nullptr};
        if (not unify_arg(own, d)) { return false; }
        continue;
      }
      const auto g = sc::FindArgOf(given.Args, d.Slot);
      if (not g.has_value() or not unify_arg(*g, d)) { return false; }
      continue;
    }

    // By position: the given positional arguments in order. A trailing pack takes the rest.
    if (positional >= given_positional.size() or not unify_arg(given_positional[positional++], d)) { return false; }
    if (i + 1 == declared_args.size() and is_variadic and positional != given_positional.size()) { return false; }
  }
  return true;
}

auto spp::analyse::scopes::Unify(sc::TypeId given, sc::TypeId declared, Ctx &ctx) -> bool {
  if (given == nullptr or declared == nullptr) { return false; }
  auto const &d = sc::HeaderOf(declared);

  // A parameter of the pattern binds what is opposite it: as given ("T" opposite "&Str" is "&Str"), or, written with
  // a convention ("&T"), what that convention is over ("&T" opposite "&Str" is "Str"). "Self" (0) is not one: it is
  // the enclosing type, which the pattern does not bind.
  if (d.Kind == sc::TypeKey::Tag::TypeParam and d.TypeParamId != 0) {
    if (d.Conv == 0) { return Bind(d.TypeParamId, given, ctx); }
    const auto given_conv = static_cast<ConventionTag>(sc::HeaderOf(given).Conv);
    // Todo: given first, the reverse of "ConventionFits"'s order, as here
    //  since "ConventionWordEq": "&mut" given for "&T" reads as unfit. No
    //  case is known to reach it ("f[T](x: &T)" takes "&mut s" already).
    return ConventionFits(given_conv, static_cast<ConventionTag>(d.Conv))
      and Bind(d.TypeParamId, sc::BareOf(given), ctx);
  }

  // The same type fits itself ("Self" opposite "Self", a closed type opposite itself); one naming parameters is
  // still walked, so each binds itself.
  if (given == declared and not sc::DoesTypeIdNameAnyGnParams(declared)) { return true; }
  auto const &g = sc::HeaderOf(given);
  if (not ConventionFits(static_cast<ConventionTag>(g.Conv), static_cast<ConventionTag>(d.Conv))) { return false; }

  // Two type packs' lists ("UnifyList").
  if (d.Kind == sc::TypeKey::Tag::Pack) {
    return g.Kind == sc::TypeKey::Tag::Pack and UnifyList(g.PackElements, d.PackElements, ctx);
  }

  // A variant pattern takes any of its members. Not when a pack is among them and the given type is a variant too:
  // the pack takes the members the others leave ("Bool or Rest" given "S32 or Bool" binds "Rest" to "S32"), as
  // the two are matched whole below, rather than the whole given variant as one member.
  const auto pattern_has_pack = d.IsVariant
    and genex::any_of(d.VariantMembers, [](const sc::TypeId m) { return PackParamOf(m) != 0; });
  if (ctx.CheckVariant and d.IsVariant and not (pattern_has_pack and g.IsVariant)) {
    for (const auto member : d.VariantMembers) {
      auto saved = ctx.Bindings;
      if (Unify(sc::BareOf(given), member, ctx) and ChoiceMeetsConstraints(ctx)) { return true; }
      ctx.Bindings = std::move(saved);
    }
  }

  // Otherwise the same class, its arguments matched.
  auto const *const g_sym = g.Symbol();
  auto const *const d_sym = d.Symbol();
  if (g_sym == nullptr or d_sym == nullptr or g_sym->Type != d_sym->Type) { return false; }
  if (d.IsVariant and g.IsVariant) {
    // A pack among the pattern's members ("Var[Variants]", "Var[None, Rest]") takes the members the others leave, as
    // its list in their canonical order: members are a set, so each other one takes whichever given member fits it.
    const auto pack = genex::find_if(d.VariantMembers, [](const sc::TypeId m) { return PackParamOf(m) != 0; });
    if (pack != d.VariantMembers.end()) {
      auto used = spp::Vec<bool>(g.VariantMembers.size(), false);
      for (const auto member : d.VariantMembers) {
        if (member == *pack) { continue; }
        auto found = false;
        for (auto i = 0uz; i < g.VariantMembers.size() and not found; ++i) {
          if (used[i]) { continue; }
          auto saved = ctx.Bindings;
          if (Unify(g.VariantMembers[i], member, ctx) and ChoiceMeetsConstraints(ctx)) { used[i] = found = true; }
          else { ctx.Bindings = std::move(saved); }
        }
        if (not found) { return false; }
      }
      auto rest = spp::Vec<sc::TypeId>();
      for (auto i = 0uz; i < g.VariantMembers.size(); ++i) {
        if (not used[i]) { rest.push_back(g.VariantMembers[i]); }
      }
      return Bind(PackParamOf(*pack), sc::PackIdOf(rest), ctx);
    }
    if (g.VariantMembers.size() != d.VariantMembers.size()) { return false; }
    for (auto i = 0uz; i < d.VariantMembers.size(); ++i) {
      if (not Unify(g.VariantMembers[i], d.VariantMembers[i], ctx)) { return false; }
    }
    return true;
  }

  // "()" is keyed as "Tup" itself ("InstanceIdOfArgs"): opposite a tuple pattern its pack is the empty list, not the
  // template's own parameter.
  if (g.Kind == sc::TypeKey::Tag::Symbol and d.Kind == sc::TypeKey::Tag::Inst
    and utils::type_predicates::IsTypeTuple(sc::TypeRef::Of(sc::BareOf(given), ctx.Given), ctx.Given)) {
    return genex::all_of(sc::ArgsOf(d.Args), [&ctx](sc::TypeIdArg const &arg) {
      return sc::IsPackTypeId(arg.TypeVal)
        and UnifyList(spp::Vec<sc::TypeId>(), sc::HeaderOf(arg.TypeVal).PackElements, ctx);
    });
  }
  return UnifyArgs(g, d, *d_sym, ctx);
}

auto spp::analyse::scopes::Unify(sc::CompId given, sc::CompId declared, Ctx &ctx) -> bool {
  if (given == nullptr or declared == nullptr) { return false; }
  if (declared->Kind == sc::CompKey::Part::Param) { return Bind(declared->ParamId, given, ctx); }

  // A pack, a tuple, an array and an object match part by part, an object's type as well. Anything else is the same
  // value by identity.
  using Part = sc::CompKey::Part;
  const auto kind = declared->Kind;
  if (given->Kind == kind and kind == Part::Pack) { return UnifyList(given->Kids, declared->Kids, ctx); }
  if (given->Kind == kind and (kind == Part::Tuple or kind == Part::Array or kind == Part::Object)) {
    if (given->Kids.size() != declared->Kids.size()) { return false; }
    if (kind == Part::Object and not Unify(sc::TypeIdOfWord(given->Type), sc::TypeIdOfWord(declared->Type), ctx)) {
      return false;
    }
    for (auto i = 0uz; i < declared->Kids.size(); ++i) {
      if (not Unify(given->Kids[i], declared->Kids[i], ctx)) { return false; }
    }
    return true;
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
    .Bindings = bindings, .CheckVariant = check_variant, .CheckConstraints = check_constraints,
    .Given = given_scope, .Declared = declared_scope};
  return Unify(given, declared, ctx) and (not check_constraints or (
    TypeBindingsMeetConstraints(bindings, given_scope, declared_scope) and CompBindingsMeetConstraints(bindings)));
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
