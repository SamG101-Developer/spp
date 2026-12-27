module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.borrows;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.type_ast;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ConventionTag);

namespace spp::analyse::utils::borrows {
  /// Check if one scope is the descendant of another (and not
  /// the same as the other), with a reverse ancestor lookup.
  static auto StrictlyInside(Opt<Scope const&> scope, Opt<Scope const&> outer) -> bool;

  /// Raise a conflict: moving or writing over what a loan holds is E85 ("Moved"), any other overlapping use E20.
  [[noreturn]] static auto RaiseConflict(memory_state::LoanConflict const &conflict) -> void;

  /// Raise if "place", used by "use" ("exclusive" as in "CheckAgainstLoans"), overlaps a borrow the call being checked
  /// holds: they are all live while it runs.
  static auto CheckCallLoans(
    regions::PlaceAt const &place, bool exclusive, memory_state::LoanSet const &call_loans, Ast const &use) -> void;
}

auto spp::analyse::utils::borrows::CheckCallLoans(
  regions::PlaceAt const &place, const bool exclusive, memory_state::LoanSet const &call_loans, Ast const &use)
  -> void {
  for (auto const &loan : call_loans) {
    spp::RaiseIf<errors::SppMemoryOverlapUsageError>(
      (exclusive or loan.IsMut) and regions::Overlap(loan.Borrowed, place),
      ERR_ARGS(*loan.Borrowed.Site, use));
  }
}

auto spp::analyse::utils::borrows::RaiseConflict(
  memory_state::LoanConflict const &conflict) -> void {
  RaiseIf<errors::SppMovingEscapingBorrowedMemoryError>(conflict.Moved, ERR_ARGS(*conflict.First, *conflict.Second));
  Raise<errors::SppMemoryOverlapUsageError>(ERR_ARGS(*conflict.First, *conflict.Second));
}

auto spp::analyse::utils::borrows::StrictlyInside(
  Opt<Scope const&> scope, Opt<Scope const&> outer) -> bool {
  return scope.has_value() and outer.has_value() and ToPtr(scope) != ToPtr(outer) and scope->IsWithin(*outer);
}

/// [CHECKED]
auto spp::analyse::utils::borrows::ConflictWith(
  memory_state::Loan &loan, memory_state::LoanConflict const &conflict,
  ScopeManager const &sm) -> void {
  // A loan "acts only when used" when it is borrowed or yielded,
  // or the symbol's type is a generator or closure. That is, it
  // doesn't do anything passively with the load, an action has
  // to occur - call the closure, resume the generator etc.
  const auto acts_only_when_used = [&] {
    const auto holder = loan.Holder;
    if (holder == nullptr or holder->Type == nullptr) { return false; }

    if (holder->IsBorrow() or loan.Yielded) { return true; }

    // Check for a generator or closure type: a class superimposing a
    // generator ("Indexed[T]", "!extends[GenOnce[T]]") is one too.
    // Todo: what about normal functions, could they trip this?
    const auto type = holder->TypeRefIn(*sm.CurrentScope);
    return type.Symbol != nullptr and (
      marker_sups::GenSupOf(type, *sm.CurrentScope).Symbol != nullptr
      or type_predicates::IsTypeFunction(type, *sm.CurrentScope));
  };

  // A holder being given another value lets go of this loan
  // then ("g = items(&mut w)", "g" borrowing "w" already): only
  // a way out before that leaves it to be used.
  const auto being_replaced = [&] {
    return loan.Holder != nullptr and genex::any_of(
      memory_state::FlowOf(*sm.CurrentScope)->Values, [&](auto const *value) { return value->Replaces == loan.Holder; });
  };

  // If the loan is not escaped, and only acts when it's used,
  // set the conflict value on it to the conflict that was
  // passed into this function.
  if (being_replaced() or (not loan.Escaped and acts_only_when_used())) {
    if (not loan.Conflict.has_value()) { loan.Conflict = conflict; }
    return;
  }

  RaiseConflict(conflict);
}

/// [CHECKED]
auto spp::analyse::utils::borrows::RaiseIfConflictedUse(
  VariableSymbol const &holder, Scope const &scope) -> void {
  // Get the loans in the scope, and then filter them to the
  // loans held by the "holder".
  for (const auto loan : memory_state::LoansHeldBy(memory_state::LoansOf(scope), holder)) {
    if (loan->Conflict.has_value()) { RaiseConflict(*loan->Conflict); }
  }
}

/// [CHECKED]
auto spp::analyse::utils::borrows::CheckAgainstLoans(
  regions::PlaceAt const &place, const bool exclusive,
  memory_state::LoanSet &loans, memory_state::LoanSet const &call_loans,
  Ast const &use, ScopeManager const &sm) -> void {
  CheckCallLoans(place, exclusive, call_loans, use);

  // A loan the body holds is live while its holder is
  // still to be used. A call's loan in the body ("Loan::InCall")
  // refuses moves and overwrites here, and a written "&mut" that
  // can replace what it reaches ("RefuseReplacingCallLoans").
  for (auto &loan : loans) {
    if (loan.InCall != nullptr) { continue; }
    if (not((exclusive or loan.IsMut) and regions::Overlap(loan.Borrowed, place))) { continue; }
    ConflictWith(loan, memory_state::LoanConflict{.Moved = false, .First = loan.Borrowed.Site, .Second = &use}, sm);
  }
}

auto spp::analyse::utils::borrows::RefuseReplacingCallLoans(
  regions::PlaceAt const &place, memory_state::LoanSet const &loans, Ast const &use) -> void {
  if (not place.Of.has_value() or place.Of->Root == nullptr) { return; }
  // A loan reached through an owner has an opaque step (an index or a method's result, "v[0]" a borrow into "v"'s
  // buffer) below the place written; a borrow of a name or a field ("&s", "&s.a") is the place itself.
  const auto depth = place.Of->Steps.size();
  const auto through_owner = [depth](memory_state::Loan const &loan) {
    auto const &steps = loan.Borrowed.Of->Steps;
    return steps.size() > depth and genex::any_of(steps | genex::views::drop(depth), [](auto const &s) { return s.Opaque; });
  };
  for (auto const &loan : loans) {
    if (loan.InCall == nullptr or not loan.Borrowed.Of.has_value()) { continue; }
    spp::RaiseIf<errors::SppMemoryOverlapUsageError>(
      regions::Overlap(loan.Borrowed, place) and through_owner(loan), ERR_ARGS(*loan.Borrowed.Site, use));
  }
}

auto spp::analyse::utils::borrows::ConflictWithLoansOn(
  memory_state::LoanSet &loans, VariableSymbol const &root, Ast const &use, ScopeManager const &sm) -> void {
  for (auto &loan : loans) {
    if (memory_state::RootOf(loan) != &root) { continue; }
    ConflictWith(loan, memory_state::LoanConflict{.Moved = true, .First = memory_state::HeldAt(loan), .Second = &use}, sm);
  }
}

auto spp::analyse::utils::borrows::HoldBorrow(
  regions::PlaceAt const &place, const bool exclusive, memory_state::LoanSet &loans,
  memory_state::LoanSet &call_loans, Ast const &use, ScopeManager const &sm) -> void {
  CheckAgainstLoans(place, exclusive, loans, call_loans, use, sm);
  call_loans.emplace_back(memory_state::Loan{.Borrowed = place, .IsMut = exclusive});
}

auto spp::analyse::utils::borrows::HoldCallBorrow(
  regions::PlaceAt const &place, const bool exclusive, memory_state::LoanSet &call_loans, Ast const &use) -> void {
  CheckCallLoans(place, exclusive, call_loans, use);
  call_loans.emplace_back(memory_state::Loan{.Borrowed = place, .IsMut = exclusive});
}

auto spp::analyse::utils::borrows::EnforceBorrowsOutliveHolder(
  VariableSymbol const &holder, Opt<VariableSymbol const&> from,
  Ast const &owner, ScopeManager const &sm) -> void {

  // Create a combined list of loans held by the provided
  // "holder" symbol and the "from" symbol (combined).
  auto const &loans = memory_state::LoansOf(*sm.CurrentScope);
  auto carried = memory_state::LoansHeldBy(loans, holder);
  const auto from_loans = from.has_value() ? memory_state::LoansHeldBy(loans, *from) : decltype(carried)();
  carried.append_range(from_loans);

  // For each loan in the carried list, check that the
  // borrow definition scope is strictly inside the scope
  // of the holder symbol.
  for (const auto loan : carried) {
    const auto root = memory_state::RootOf(*loan);
    RaiseIf<errors::SppBorrowLifetimeIncreaseError>(
      root != nullptr and StrictlyInside(FromPtr(root->ScopeDefinedIn), FromPtr(holder.ScopeDefinedIn)),
      ERR_ARGS(owner, *holder.Name, *loan->Borrowed.Site));
  }

  // A borrow binding given on by name that holds no loan
  // (a pattern's "&val", a parameter) is valid no longer
  // than itself, so the holder may not outlive it either.
  if (not from.has_value() or from->MemInfo->AstBorrowed == nullptr) { return; }
  if (not from_loans.empty()) { return; }
  RaiseIf<errors::SppBorrowLifetimeIncreaseError>(
    StrictlyInside(FromPtr(from->ScopeDefinedIn), FromPtr(holder.ScopeDefinedIn)),
    ERR_ARGS(owner, *holder.Name, *from->MemInfo->AstBorrowed));
}
