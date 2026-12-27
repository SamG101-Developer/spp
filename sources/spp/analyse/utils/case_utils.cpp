module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.case_utils;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.pattern_solver;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.ast;
import spp.asts.boolean_literal_ast;
import spp.asts.case_expression_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_else_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.object_initializer_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;
import spp.utils.uid;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::analyse::utils::pattern_solver, CaseCoverage);
use_alias(spp::analyse::utils::pattern_solver, MatchPlan);
use_alias(spp::analyse::utils::pattern_solver, PatternCheck);
use_alias(spp::analyse::utils::pattern_solver, SubjectEdges);
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, Ast);
use_alias(spp::asts, AstClone);
use_alias(spp::asts, BooleanLiteralAst);
use_alias(spp::asts, CaseExpressionAst);
use_alias(spp::asts, CaseExpressionBranchAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, ObjectInitializerAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, SubjectOnMatch);

namespace spp::analyse::utils::case_utils {
  using pattern_solver::PathStep;

  /// Join the two edges passing "branch" over after its guard ran:
  /// its patterns not matching ("before") and its guard answering
  /// false ("checked.AfterGuard"). Records each edge's drops on the branch,
  /// and returns the joined state the next branch starts from.
  static auto CarryGuardMoves(
    CaseExpressionBranchAst &branch, CaseExpressionBranchAst::Checked const &checked,
    memory_state::ScopeSnapshot const &before, Vec<VariableSymbol*> const &syms,
    Map<VariableSymbol const*, Scope const*> const &owners, ScopeManager &sm,
    CompilerMetaData &meta) -> memory_state::ScopeSnapshot;

  /// The comptime value at "path" in the comptime value "value": a
  /// payload is the member's value itself; a field is read out of a
  /// tuple, an array or an object. None when "value" does not have
  /// the field (it holds another member of a variant).
  static auto CompTimeValueAt(
    ExpressionAst const &value, Vec<PathStep> const &path) -> Unique<ExpressionAst>;
}

auto spp::analyse::utils::case_utils::CompTimeValueAt(
  ExpressionAst const &value, Vec<PathStep> const &path) -> Unique<ExpressionAst> {
  auto out = AstClone(&value);
  for (auto const &step : path) {
    if (step.K == PathStep::Kind::Payload) { continue; }
    if (const auto tup = out->To<TupleLiteralAst>(); tup != nullptr and step.Index < tup->Elems.size()) {
      out = AstClone(tup->Elems[step.Index]);
    }
    else if (const auto arr = out->To<ArrayLiteralExplicitElementsAst>();
      arr != nullptr and step.Index < arr->Elems.size()) {
      out = AstClone(arr->Elems[step.Index]);
    }
    else if (const auto obj = out->To<ObjectInitializerAst>(); obj != nullptr) {
      out = comp_time_intrinsics::GetCompTimeAttrValue(*obj, *step.Name);
    }
    else { return nullptr; }
    if (out == nullptr) { return nullptr; }
  }
  return out;
}

auto spp::analyse::utils::case_utils::BindSubjectCompTimeValue(
  pattern_solver::MatchPlan const &plan, ExpressionAst const &value) -> void {
  // The subject's comptime value, and each test's value at its
  // path in it.
  SPP_ASSERT(plan.Subject != nullptr);
  plan.Subject->CompTimeValue = AstClone(&value);
  for (auto const &branch : plan.Branches) {
    for (auto const &checks : branch.Checks) {
      for (auto const &check : checks) {
        if (check.Value != nullptr) { check.Value->CompTimeValue = CompTimeValueAt(value, check.Path); }
      }
    }
  }
}

auto spp::analyse::utils::case_utils::ResolvePatternChecks(
  pattern_solver::MatchPlan const &plan, Vec<pattern_solver::PatternCheck> const &checks, ScopeManager &sm,
  CompilerMetaData &meta) -> bool {
  // Every check has to hold. A tag holds when the comptime value
  // there is an object of one of the members (one of another type
  // does not; a value that is no object says nothing, so passes).
  // A literal holds when its "eq" call does; one whose value the
  // subject does not have (another member of a variant) does not.
  for (auto const &check : checks) {
    if (check.K == PatternCheck::Kind::Tag) {
      const auto subject = plan.Subject != nullptr ? plan.Subject->CompTimeValue.get() : nullptr;
      if (subject == nullptr) { continue; }
      const auto value = CompTimeValueAt(*subject, check.Path);
      if (value == nullptr) { return false; }
      const auto obj = value->To<ObjectInitializerAst>();
      if (obj == nullptr) { continue; }
      const auto held = obj->Type.In(*sm.CurrentScope);
      const auto is_member = genex::any_of(check.MemberRefs, [&](auto const &member) {
        return type_compare::TypeEq(member, held, *sm.CurrentScope, *sm.CurrentScope);
      });
      if (not is_member) { return false; }
      continue;
    }
    if (check.Value->CompTimeValue == nullptr) { return false; }
    check.Call->EvaluateCompTime(sm, meta);
    const auto result = meta.CompTimeResult != nullptr ? meta.CompTimeResult->To<BooleanLiteralAst>() : nullptr;
    if (result == nullptr or not result->CppVal()) { return false; }
  }
  return true;
}

auto spp::analyse::utils::case_utils::JoinBranches(
  const Span<Unique<CaseExpressionBranchAst> const> branches, ScopeManager &sm,
  CompilerMetaData &meta) -> type_join::TypeJoin {
  // A branch that diverges ("ret" from a branch) passes no value
  // back to the binding, so it is no value for the others to agree
  // with. An error points at a branch's final member.
  auto join = type_join::TypeJoin(meta.AssignmentTargetType, FromPtr(sm.CurrentScope), FromPtr(meta.AssignmentTarget.get()));
  for (auto const &branch : branches) {
    auto const *const final_member = branch->Body->FinalMember();
    join.Give(
      final_member != nullptr ? *static_cast<Ast const*>(final_member) : *static_cast<Ast const*>(branch.get()),
      branch->InferType(sm, meta), *sm.CurrentScope, branch->Diverges(sm, meta));
  }
  return join;
}

auto spp::analyse::utils::case_utils::CarryGuardMoves(
  CaseExpressionBranchAst &branch, CaseExpressionBranchAst::Checked const &checked,
  memory_state::ScopeSnapshot const &before, Vec<VariableSymbol*> const &syms,
  Map<VariableSymbol const*, Scope const*> const &owners, ScopeManager &sm,
  CompilerMetaData &meta) -> memory_state::ScopeSnapshot {
  // Two edges pass a guarded branch over: its patterns did not
  // match, so the guard never ran ("before"), or the guard ran and
  // answered false ("AfterGuard"). They meet at the next branch,
  // where they are joined as any paths are: a value one holds and
  // the other does not is dropped on the edge still holding it, so
  // past the branch it is held on neither (E8 on a later use). Only
  // what the guard itself changed is carried: what checking the
  // patterns did stays in the branch.
  auto const &before_guard = *checked.BeforeGuard;
  auto const &after_guard = *checked.AfterGuard;
  const auto changed = syms | genex::views::filter([&](auto const *sym) {
    const auto guard_false = memory_state::StateIn(after_guard, *sym);
    return not memory_state::SameShape(memory_state::StateIn(before_guard, *sym), guard_false);
  }) | genex::to<Vec>();
  auto drops = drop_utils::JoinPaths(
    changed, {{&before, &branch, &branch}, {&after_guard, branch.Guard.get(), branch.Guard.get()}}, owners, sm, meta);
  auto &on_branch = meta.Facts->Branches.Edit(branch);
  on_branch.BadMatch = std::move(drops[0]);
  drop_utils::AddDrops(on_branch.BadGuard, std::move(drops[1]));
  return memory_state::SnapshotSymbols(syms, *sm.CurrentScope);
}

auto spp::analyse::utils::case_utils::ValidateInconsistentMemory(
  CaseExpressionAst &parent, CaseCoverage const &coverage, Opt<SubjectEdges const&> subject_edges,
  Vec<VariableSymbol*> const &condition_temporaries, Vec<VariableSymbol*> const &held_in_first_branch,
  ScopeManager &sm, CompilerMetaData &meta) -> Vec<drop_utils::OwnedValue> {
  auto const &branches = parent.Branches;

  // The symbols whose states are joined, the condition's
  // temporaries among them.
  const auto var_syms = memory_state::JoinedSymbols(*sm.CurrentScope, condition_temporaries);

  // The state each branch starts from, and the path that falls
  // through every branch, where there is one: the state before
  // the "case", with the moves of the guards passed over carried
  // on ("CarryGuardMoves"). Each branch's state is kept to be
  // joined: path "i" is branch "i"'s, and the last falls through.
  const auto owners = drop_utils::OwnersAround(*sm.CurrentScope, meta);
  auto pre_analysis = memory_state::SnapshotSymbols(var_syms, *sm.CurrentScope);
  auto paths = Vec<memory_state::ScopeSnapshot>();
  auto diverges = Vec<bool>();
  for (auto const &[i, branch] : branches | genex::views::enumerate) {
    // The branch applies its match edge to the subject.
    meta.CaseSubjectOnMatch = subject_edges.has_value()
      ? subject_edges->OnMatch[i]
      : SubjectOnMatch::kKeep;
    // An "is" hands its bindings, views of its subject, to the
    // statement it is in, so its branches drop none.
    const auto checked = branch->CheckMemory(not parent.IsFromIsExpr(meta), sm, meta);
    diverges.emplace_back(checked.Diverges);
    paths.emplace_back(memory_state::SnapshotSymbols(var_syms, *sm.CurrentScope));
    memory_state::RestoreSnapshot(pre_analysis);

    // Past the first branch, a boolean condition answered false, so
    // what it held only where it was true is not held.
    if (i == 0 and not held_in_first_branch.empty()) {
      for (auto *const sym : held_in_first_branch) { memory_state::StateOf(*sm.CurrentScope, *sym).MovedBy(parent); }
      pre_analysis = memory_state::SnapshotSymbols(var_syms, *sm.CurrentScope);
    }
    if (checked.AfterGuard.has_value()) {
      pre_analysis = CarryGuardMoves(*branch, checked, pre_analysis, var_syms, owners, sm, meta);
    }
  }

  // On the fall-through path, the subject holds whichever
  // members no branch matched.
  paths.emplace_back(std::move(pre_analysis));
  const auto branch_of = [&](const std::size_t i) -> CaseExpressionBranchAst* {
    return i < branches.size() ? branches[i].get() : nullptr;
  };

  // The paths out of the "case": each branch that finishes (one
  // that diverges leaves no state behind to agree with: a "ret",
  // an "exit", or the "skip" an iterable loop's exhausted "else"
  // makes) and is reachable (not after every value was matched);
  // and the fall-through path, where there is one. The first branch that finishes is the path
  // carried on.
  auto leaves = Vec<bool>();
  auto first_finishing = Opt<std::size_t>();
  for (auto i = 0uz; i < branches.size(); ++i) {
    if (not diverges[i] and not first_finishing.has_value()) { first_finishing = i; }
    leaves.emplace_back(not diverges[i] and coverage.Reachable[i]);
  }
  leaves.emplace_back(coverage.FallsThrough);

  // A path is named by its branch, or by the "case" itself
  // where the branch was generated (a lowered "is" builds an
  // "else" with no source of its own) and so has nowhere to
  // point - or, the lowered "case" having no "case" token
  // either, by its condition, which is the "is" expression's
  // subject as written.
  auto case_named = parent.PosStart() != 0 or meta.CaseCondition == nullptr
    ? &parent
    : static_cast<Ast*>(meta.CaseCondition);
  const auto path_of = [case_named](CaseExpressionBranchAst *branch) -> Ast* {
    return branch != nullptr and branch->PosStart() != 0 ? static_cast<Ast*>(branch) : case_named;
  };
  const auto first_branch = first_finishing.has_value() ? path_of(branch_of(*first_finishing)) : case_named;
  auto const &first_path = paths[first_finishing.value_or(branches.size())];

  // The state after the "case" is every path's state out of it,
  // joined, each path dropping at its end (the branch's, or the
  // "case"'s for falling through) what of a scope around the "case"
  // it holds and another does not. A branch's own symbols exist only
  // in that branch.
  auto leaving = Vec<std::size_t>();
  auto join_paths = Vec<drop_utils::JoinPath>();
  for (auto i = 0uz; i < paths.size(); ++i) {
    if (not leaves[i]) { continue; }
    auto *const branch = branch_of(i);
    leaving.emplace_back(i);
    join_paths.push_back({&paths[i], path_of(branch), branch != nullptr ? static_cast<Ast const*>(branch) : &parent});
  }
  const auto carried = drop_utils::JoinPath{&first_path, first_branch, first_branch};
  auto path_drops = drop_utils::JoinPaths(var_syms, join_paths, owners, sm, meta, carried);

  // The temporaries the condition made ("a < f() < b") are held on
  // every path out, and nothing after the "case" names them: each
  // path drops what it still holds.
  for (auto *const sym : condition_temporaries) {
    drop_utils::DropOnEveryPath(*sym, *sm.CurrentScope, join_paths, path_drops, sm, meta);
  }
  auto fall_through_drops = Vec<drop_utils::OwnedValue>();
  for (auto k = 0uz; k < leaving.size(); ++k) {
    drop_utils::SortNewestFirst(path_drops[k]);
    auto *const branch = branch_of(leaving[k]);
    if (branch == nullptr) { fall_through_drops = std::move(path_drops[k]); }
    else { drop_utils::AddDrops(meta.Facts->Branches.Edit(*branch).End, std::move(path_drops[k])); }
  }

  // The loans held after the "case", likewise; the condition's temporaries hold none past it.
  memory_state::LoansOf(*sm.CurrentScope) =
    drop_utils::JoinedPathLoans(join_paths, *sm.CurrentScope, first_path.Loans, FromPtr(first_branch));
  auto &loans = memory_state::LoansOf(*sm.CurrentScope);
  for (auto const *const sym : condition_temporaries) { loan_utils::ReleaseLoans(loans, *sym); }
  return fall_through_drops;
}

auto spp::analyse::utils::case_utils::ApplySubjectOnMatch(
  ScopeManager &sm,
  CompilerMetaData const &meta)
  -> void {
  // "case x of" takes the symbol itself; "case x.inner of" takes
  // one region of it, a partial move like any other. A pattern that
  // moved a part out of it ("is P(a, ..)") takes it apart, as "let
  // P(a, ..) = x" does: what it left unbound is dropped part by part,
  // and its own "drop" does not run (else a "Drop" type with a part
  // gone was E106). One that moved nothing ("is P(..)") only tested it.
  if (meta.CaseSubject == nullptr or meta.CaseCondition == nullptr) { return; }
  if (meta.CaseSubjectOnMatch != SubjectOnMatch::kTake) { return; }
  const auto region = regions::PlaceOf(*meta.CaseCondition, *sm.CurrentScope, meta);
  auto const &owner = region.has_value() ? *region->Root : *meta.CaseSubject;
  const auto moved_a_part = region.has_value() and genex::any_of(
    memory_state::StateOf(*sm.CurrentScope, owner).PartialMoves, [&](auto const &part) {
      return part.Of.has_value() and part.Of->Steps.size() > region->Steps.size()
        and regions::Relate(*region, *part.Of) == regions::MemRegionRelation::Contains;
    });
  mem_utils::TakeApart(*meta.CaseSubject, *meta.CaseCondition, *meta.CaseCondition, moved_a_part, sm, meta);
}
