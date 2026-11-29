module;
#include <spp/macros.hpp>

module spp.analyse.utils.comp_constraints;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.expression_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);

namespace spp::analyse::utils::comp_constraints {
  /// "FindUnmetCompConstraint" for one set of bindings: the pack, if "param" is one, bound to one element.
  static auto FindUnmetAtom(
    GenericParameterAst const &param, Scope const &written_scope, GenericSubst const &bindings,
    ScopeManager &sm, CompilerMetaData &meta, Vec<std::uint64_t> const &left_to_use) -> Opt<UnmetCompAtom>;

  /// Whether an operand is known not to be a float: an integer or Bool value, a comp parameter of an integer or Bool
  /// type, or an operation on one (both operands of an operation are of one type). A constant through a type, an
  /// opaque part, or a parameter of a generic type might be one.
  static auto IsKnownNonFloat(
    CompId operand) -> bool;

  /// The comparison opposite to "op" on the same operands, and whether its operands swap: "x > y" negated is "y >=
  /// x", "x == y" negated "x != y". None for an operator with no opposite comparison.
  static auto NegatedOp(
    StrView op) -> Opt<Pair<StrView, bool>>;

  /// The constraint atoms of "params", as facts: what is known of them where they are not bound.
  static auto FactsOf(
    Vec<VariableSymbol const*> const &params) -> Vec<CompId>;

  /// The registered comp parameters "read" names by key ("scopes::ParamsNamedBy").
  static auto ParamSymbolsNamedBy(
    CompId read) -> Vec<VariableSymbol const*>;

  /// "bindings" with "param_id" bound to "value" in place of what it was bound to.
  static auto Rebound(
    GenericSubst const &bindings, std::uint64_t param_id, CompId value) -> GenericSubst;

  /// An operation of interned parts, interned.
  static auto OpOf(
    StrView op, CompId lhs, CompId rhs) -> CompId;
}

auto spp::analyse::utils::comp_constraints::FindUnmetCompConstraint(
  GenericParameterAst const &param, Scope const &written_scope, GenericSubst const &bindings,
  ScopeManager &sm, CompilerMetaData &meta, Vec<std::uint64_t> const &left_to_use) -> Opt<UnmetCompAtom> {
  if (not param.IsVariadic()) { return FindUnmetAtom(param, written_scope, bindings, sm, meta, left_to_use); }

  // A pack's constraint holds per element. Its list is what it is bound to; anything else bound (a template's pack
  // forwarded whole) is its one element, the forwarded pack, which its own constraint is the facts of.
  const auto pid = param.ParamId();
  const auto bound = genex::find_if(bindings.CompParams, [&](auto const &binding) { return binding.first == pid; });
  if (bound == bindings.CompParams.end() or bound->second == nullptr) { return Nullopt; }
  const auto elements = scopes::IsPackCompId(bound->second) ? bound->second->Kids : Vec<CompId>{bound->second};
  for (auto i = 0uz; i < elements.size(); ++i) {
    if (auto unmet = FindUnmetAtom(param, written_scope, Rebound(bindings, pid, elements[i]), sm, meta, left_to_use)) {
      unmet->Element = i;
      return unmet;
    }
  }
  return Nullopt;
}

auto spp::analyse::utils::comp_constraints::FindUnmetAtom(
  GenericParameterAst const &param, Scope const &written_scope, GenericSubst const &bindings,
  ScopeManager &sm, CompilerMetaData &meta, Vec<std::uint64_t> const &left_to_use) -> Opt<UnmetCompAtom> {
  auto const &scope = *sm.CurrentScope;
  const auto sub = ExprSubst::Across(written_scope, bindings, scope);
  const auto names_left = [&](ExpressionAst const &atom) {
    return not left_to_use.empty() and type_predicates::AnyCompPart(atom, [&](IdentifierAst const &name) {
      auto const *const var = written_scope.FindVarSymbol(&name);
      return var != nullptr and var->Kind == VariableKind::GnCompParam and genex::contains(left_to_use, var->ParamId());
    });
  };
  for (auto const &[atom, _] : param.GetCompConstraints()) {
    if (names_left(*atom)) { continue; }
    // Read with the arguments in, which folds an operation of values ("ReadComp"), and judged by key, before analysis:
    // one still naming an enclosing declaration's parameters ("g[a]()" inside "fun f[cmp a: U32]") is met when that
    // declaration's own atoms imply it, as a generic type meets the constraints it declares ("UnmetConstraint").
    auto read = type_resolution::ReadComp(*atom, sub);
    const auto read_id = scope.CompIdOf(*read);
    const auto shown_of = [&] { return atom->To<IdentifierAst>() != nullptr ? read : atom->ReadExpr(sub); };
    auto verdict = JudgeAtom(read_id);
    auto const *enclosing = static_cast<VariableSymbol const*>(nullptr);
    if (verdict == AtomVerdict::Unmet) {
      const auto named = ParamSymbolsNamedBy(read_id);
      enclosing = named.empty() ? nullptr : named[0];
    }

    // An opaque part: one still naming an enclosing parameter inside it ("is_pow2(c)") is implied by that parameter's
    // facts or not, by spelling, with nothing analysed. A closed one ("is_pow2(16_uz)") names nothing of where it is
    // read, so it is analysed and folded where it is written, where what it calls is visible (a "cmp fun" beside the
    // parameter, not imported where it is used), as an instance's body is analysed in its declaration's scope.
    if (verdict == AtomVerdict::Undecided) {
      if (const auto named = GnCompParamsNamedBy(*read, scope); not named.empty()) {
        verdict = IsAtomImplied(read_id, FactsOf(named)) ? AtomVerdict::Met : AtomVerdict::Unmet;
        enclosing = named[0];
      }
      else {
        auto written_sm = sm.NewManagerAt(const_cast<Scope*>(&written_scope));
        const auto _meta_guard = MetaGuard(&meta);
        meta.CompTimeResult = nullptr;
        read->Stage7_AnalyseSemantics(&written_sm, &meta);
        read->EvaluateCompTime(&written_sm, &meta);
        if (meta.CompTimeResult != nullptr) {
          if (auto const *const truth = written_scope.CompIdOf(*meta.CompTimeResult)->AsBool(); truth != nullptr) {
            verdict = *truth ? AtomVerdict::Met : AtomVerdict::Unmet;
          }
        }
      }
    }
    if (verdict == AtomVerdict::Unmet) {
      return UnmetCompAtom{.Atom = atom, .Read = shown_of(), .Enclosing = enclosing};
    }
  }
  return Nullopt;
}

auto spp::analyse::utils::comp_constraints::JudgeAtom(
  const CompId read) -> AtomVerdict {
  if (read == nullptr) { return AtomVerdict::Undecided; }
  if (auto const *const truth = read->AsBool(); truth != nullptr) {
    return *truth ? AtomVerdict::Met : AtomVerdict::Unmet;
  }
  const auto named = ParamSymbolsNamedBy(read);
  if (named.empty()) { return AtomVerdict::Undecided; }
  return IsAtomImplied(read, FactsOf(named)) ? AtomVerdict::Met : AtomVerdict::Unmet;
}

auto spp::analyse::utils::comp_constraints::IsKnownNonFloat(
  CompId operand) -> bool {
  switch (operand->Kind) {
    case CompKey::Part::Value:
      return operand->AsFloat() == nullptr;
    case CompKey::Part::Op:
      return IsKnownNonFloat(operand->Kids[0]) or IsKnownNonFloat(operand->Kids[1]);
    case CompKey::Part::Param: {
      auto const *const sym = scopes::FindGnCompParamById(operand->ParamId);
      if (sym == nullptr or sym->Type == nullptr or sym->ScopeDefinedIn == nullptr) { return false; }
      auto const &scope = *sym->ScopeDefinedIn;
      return type_predicates::IsTypeBool(TypeRef::Of(*sym->Type, scope), scope)
        or type_predicates::IsTypeInteger(*sym->Type, scope);
    }
    default:
      return false;
  }
}

auto spp::analyse::utils::comp_constraints::NegatedOp(
  const StrView op) -> Opt<Pair<StrView, bool>> {
  if (op == ">") { return Pair<StrView, bool>{">=", true}; }
  if (op == ">=") { return Pair<StrView, bool>{">", true}; }
  if (op == "<") { return Pair<StrView, bool>{">=", false}; }
  if (op == "<=") { return Pair<StrView, bool>{">", false}; }
  if (op == "==") { return Pair<StrView, bool>{"!=", false}; }
  if (op == "!=") { return Pair<StrView, bool>{"==", false}; }
  return Nullopt;
}

auto spp::analyse::utils::comp_constraints::FactsOf(
  Vec<VariableSymbol const*> const &params) -> Vec<CompId> {
  auto facts = Vec<CompId>();
  for (auto const *const sym : params) {
    if (sym == nullptr or sym->CompConstraints == nullptr) { continue; }
    for (auto const &fact : *sym->CompConstraints) { facts.emplace_back(fact.Id); }
  }
  return facts;
}

auto spp::analyse::utils::comp_constraints::ParamSymbolsNamedBy(
  const CompId read) -> Vec<VariableSymbol const*> {
  auto out = Vec<VariableSymbol const*>();
  for (const auto param_id : scopes::ParamsNamedBy(read)) {
    if (auto const *const sym = scopes::FindGnCompParamById(param_id); sym != nullptr) { out.emplace_back(sym); }
  }
  return out;
}

auto spp::analyse::utils::comp_constraints::Rebound(
  GenericSubst const &bindings, const std::uint64_t param_id, const CompId value) -> GenericSubst {
  auto out = bindings;
  std::erase_if(out.CompParams, [&](auto const &binding) { return binding.first == param_id; });
  out.CompParams.emplace_back(param_id, value);
  return out;
}

auto spp::analyse::utils::comp_constraints::OpOf(
  const StrView op, const CompId lhs, const CompId rhs) -> CompId {
  return scopes::InternCompKey(CompKey::OfOp(op, lhs, rhs));
}

auto spp::analyse::utils::comp_constraints::NormaliseAtom(
  const CompId atom) -> CompId {
  if (atom == nullptr or atom->Kind != CompKey::Part::Op) { return atom; }
  const auto op = StrView(atom->Text);
  const auto lhs = NormaliseAtom(atom->Kids[0]);
  const auto rhs = NormaliseAtom(atom->Kids[1]);

  // Every ordering faces one way.
  if (op == "<") { return OpOf(">", rhs, lhs); }
  if (op == "<=") { return OpOf(">=", rhs, lhs); }
  if (op != "==" and op != "!=") { return OpOf(op, lhs, rhs); }

  // A Bool compared with a literal is itself or its negation: "b == true" is "b", "(x > y) == false" is "y >= x". A
  // negation that is not a comparison of known non-floats stays as written ("c == false").
  for (auto const &[value, other] : {Pair{lhs, rhs}, Pair{rhs, lhs}}) {
    auto const *const truth = value->AsBool();
    if (truth == nullptr) { continue; }
    if (*truth == (op == "==")) { return other; }
    if (other->Kind == CompKey::Part::Op) {
      const auto negated = NegatedOp(other->Text);
      const auto ordering = other->Text != "==" and other->Text != "!=";
      if (negated.has_value()
        and (not ordering or IsKnownNonFloat(other->Kids[0]) or IsKnownNonFloat(other->Kids[1]))) {
        const auto [neg_op, swap] = *negated;
        const auto first = swap ? other->Kids[1] : other->Kids[0];
        const auto second = swap ? other->Kids[0] : other->Kids[1];
        return NormaliseAtom(OpOf(neg_op, first, second));
      }
    }
    return OpOf("==", other, scopes::InternCompKey(CompKey::OfBool(false)));
  }

  // An equality's operands in one order, by identity.
  return std::less<CompId>{}(lhs, rhs) ? OpOf(op, lhs, rhs) : OpOf(op, rhs, lhs);
}

auto spp::analyse::utils::comp_constraints::IsAtomImplied(
  const CompId atom, Vec<CompId> const &facts) -> bool {
  // Each side read again first, so a constant named through a type that could not be read where its atom was keyed
  // ("C::k" at stage 4) is its value now, as it is on the other side.
  const auto canonical = [](const CompId id) { return NormaliseAtom(scopes::SubstituteCompId(id, GenericSubst())); };
  const auto needed = canonical(atom);
  if (needed == nullptr) { return false; }
  if (auto const *const truth = needed->AsBool(); truth != nullptr) { return *truth; }
  const auto known = facts
    | genex::views::transform(canonical)
    | genex::views::filter([](const CompId fact) { return fact != nullptr; })
    | genex::to<Vec>();
  if (genex::contains(known, needed)) { return true; }

  // With the facts' equalities in ("a == 4_u32"), it may fold, or be another fact.
  auto equal = GenericSubst();
  for (const auto fact : known) {
    if (fact->Kind != CompKey::Part::Op or fact->Text != "==") { continue; }
    for (auto const &[param, value] : {Pair{fact->Kids[0], fact->Kids[1]}, Pair{fact->Kids[1], fact->Kids[0]}}) {
      if (param->Kind == CompKey::Part::Param and value->Kind == CompKey::Part::Value) {
        equal.CompParams.emplace_back(param->ParamId, value);
      }
    }
  }
  if (equal.CompParams.empty()) { return false; }
  const auto substituted = NormaliseAtom(scopes::SubstituteCompId(needed, equal));
  if (auto const *const truth = substituted->AsBool(); truth != nullptr) { return *truth; }
  return genex::contains(known, substituted);
}

auto spp::analyse::utils::comp_constraints::GnCompParamsNamedBy(
  ExpressionAst const &read, Scope const &scope) -> Vec<VariableSymbol const*> {
  auto out = Vec<VariableSymbol const*>();
  ignore = type_predicates::AnyCompPart(read, [&](IdentifierAst const &name) {
    auto const *var = scope.FindVarSymbol(&name);
    if (var != nullptr) { var = var->AsBound(); }
    if (var != nullptr and var->Kind == VariableKind::GnCompParam and var->CompTimeValue == nullptr
      and not genex::contains(out, var)) {
      out.emplace_back(var);
    }
    return false;
  });
  return out;
}
