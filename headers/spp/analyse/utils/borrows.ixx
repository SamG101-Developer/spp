module;
#include <spp/macros.hpp>

export module spp.analyse.utils.borrows;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);


namespace spp::analyse::utils::borrows {
  /// "conflict" with "loan", met now: raised at once, unless the
  /// loan's holder acts only when it is used (a borrow binding, a
  /// generator, a closure), when it is recorded on the loan and
  /// raised only if the holder is used again ("RaiseIfConflictedUse"):
  /// a loan lasts to its holder's last use (M9.2). A holder that can
  /// act on its own (a future or a thread running in the background)
  /// keeps its loans to the end of its scope.
  SPP_EXP_FUN auto ConflictWith(
    memory_state::Loan &loan, memory_state::LoanConflict const &conflict,
    ScopeManager const &sm) -> void;

  /// Raise the conflict recorded on a loan "holder" holds, if one
  /// is: the holder is being used again, so the loan was live.
  SPP_EXP_FUN auto RaiseIfConflictedUse(
    VariableSymbol const &holder, Scope const &scope) -> void;

  /// Raise if "place", borrowed by "use" ("exclusive" for a "&mut"
  /// borrow or a move, otherwise a "&" borrow), overlaps a loan the
  /// call being checked holds ("call_loans"), and record the
  /// conflict on any loan of the body ("loans") it overlaps
  /// ("ConflictWith"): an exclusive use overlaps any loan, a "&"
  /// one only a "&mut" loan.
  SPP_EXP_FUN auto CheckAgainstLoans(
    regions::PlaceAt const &place, bool exclusive,
    memory_state::LoanSet &loans, memory_state::LoanSet const &call_loans,
    Ast const &use, ScopeManager const &sm) -> void;

  /// Raise if a written "&mut" of "place" can replace what an
  /// enclosing call's earlier argument borrows through an owner
  /// (a loan of the body held for that call, "Loan::InCall", whose
  /// place has an opaque step below "place": an index or a method's
  /// result): "k(v[0], grow(&mut v))", where
  /// growing reallocates the buffer "v[0]" points into. A whole
  /// place or an inline field stays put ("k(&s, set(&mut s))").
  SPP_EXP_FUN auto RefuseReplacingCallLoans(
    regions::PlaceAt const &place, memory_state::LoanSet const &loans, Ast const &use) -> void;

  /// Record a conflict on every loan of "root" (not still pending): "root", or a part of it, is moved or written over
  /// by "use", which leaves what the holder borrows gone ("ConflictWith").
  SPP_EXP_FUN auto ConflictWithLoansOn(
    memory_state::LoanSet &loans, VariableSymbol const &root, Ast const &use, ScopeManager const &sm) -> void;

  /// "CheckAgainstLoans", then the call holds the borrow too, so the borrows
  /// after it are checked against it.
  SPP_EXP_FUN auto HoldBorrow(
    regions::PlaceAt const &place, bool exclusive, memory_state::LoanSet &loans,
    memory_state::LoanSet &call_loans, Ast const &use, ScopeManager const &sm) -> void;

  /// "HoldBorrow" against the call's own borrows only: one the body's
  /// loans were checked against already (a closure's captures, as it
  /// captured them), or that is itself one of them (a holder's loans).
  SPP_EXP_FUN auto HoldCallBorrow(
    regions::PlaceAt const &place, bool exclusive, memory_state::LoanSet &call_loans, Ast const &use) -> void;


  /// Raise if "holder", just given a value ("owner": a "let" or
  /// an assignment), would outlive what it now borrows: the root
  /// of any loan the value carries (held by the holder, or still
  /// by "from" where they were not handed over) may not be
  /// declared in a scope nested inside the holder's. "from" is
  /// the binding the value came from, if any: a borrow binding
  /// holding no loan (a pattern's "&val") may not be either.
  SPP_EXP_FUN auto EnforceBorrowsOutliveHolder(
    VariableSymbol const &holder, Opt<VariableSymbol const&> from,
    Ast const &owner, ScopeManager const &sm) -> void;
}
