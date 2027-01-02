module;
#include <spp/macros.hpp>

export module spp.analyse.utils.loan_utils;
import spp.analyse.utils.regions;
import spp.asts.site;
import spp.utils.types;
import std;

use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);

/// What a body has lent, to whom, and how that changes hands. Which loans are
/// held where is "memory_state"'s ("LoansOf"); whether a use breaks one is
/// "borrows"'.
namespace spp::analyse::utils::loan_utils {
  /// Where paths that met disagreed about one aspect of a symbol, containing
  /// the path whose state was carried on, and one that differed from it. An
  /// error about the disagreement names both. Covers issues for "maybe init",
  /// "maybe moved", etc.
  SPP_EXP_CLS struct PathsDisagree {
    asts::Site First;
    asts::Site Other;
  };

  /// What was done to a loan's root (or a place overlapping it)
  /// while the loan was held, which is an error only if the
  /// holder is used again: the root moved or written over, or
  /// borrowed or read where the loan allows neither. "Second"
  /// is the conflicting use.
  SPP_EXP_CLS struct LoanConflict {
    bool Moved = false;
    asts::Site First;
    asts::Site Second;
  };

  /// A "loan" is a special borrow, that can be held past the expression that
  /// created it. This is used for coroutines or asynchronously-called functions
  /// receiving a borrowed argument, a closure capturing it, or a coroutine
  /// yielding a borrow. Whilst held, the underlying owned value is locked, and
  /// the law of exclusivity is enforced.
  SPP_EXP_CLS struct Loan {
    regions::PlaceAt Borrowed;
    bool IsMut = false;
    VariableSymbol *Holder = nullptr;

    /// If this loan is from a generator yielding mutable borrows. This flag is
    /// needed because each yield will invalidate the previous, in order to
    /// enforce the law of exclusivity properly.
    bool Yielded = false;

    /// Held on only some of the paths that met, and which. Errors when one path
    /// creates the escaping borrow and another doesn't, leaving an inconsistent
    /// state, followed by using the owned value underpinning the loan.
    Opt<PathsDisagree> Maybe;

    /// A conflict that has been triggered but not raised, because it gets
    /// raised on the next use, because of the trigger (that was valid on its
    /// own).
    Opt<LoanConflict> Conflict;

    /// The holder, a borrow binding, was passed on somewhere that is not
    /// tracked (a block's or a branch's result): whatever now carries the
    /// borrow can be used without its holder being, so a conflict with it is
    /// raised at once. Handing it on by name ("TransferLoans") tracks it again.
    bool Escaped = false;

    /// Held by a call whose arguments are still being checked ("f(&x, g(x))"):
    /// one argument's borrow, put in the body for the arguments after it, so a
    /// move or overwrite nested in one is refused at once (no holder to wait
    /// for). Shared, whatever the borrow: a read before the call runs is fine.
    /// Ended with the call's arguments ("ReleaseCallLoans").
    Ast const *InCall = nullptr;

    /// Gained by a value there already ("v.append(&a)"), which may hold others:
    /// gained on only some of the paths that met, it is held after them, and
    /// that is no disagreement ("Maybe").
    bool Gained = false;
  };

  /// Every loan held in one function (or closure) body ("FlowState").
  SPP_EXP_CLS using LoanSet = Vec<Loan>;

  /// The loans "holder" holds.
  SPP_EXP_FUN auto LoansHeldBy(
    LoanSet const &loans, VariableSymbol const &holder) -> Vec<Loan const*>;

  /// Have "keeper" hold "loan" too, if it does not: it was given a value that
  /// holds it, and may have kept that. "gained" as in "Loan::Gained".
  SPP_EXP_FUN auto KeepLoan(
    LoanSet &loans, Loan const &loan, VariableSymbol &keeper, bool gained = false) -> void;

  /// End every loan "holder" holds, as it ends (its scope ends, it
  /// is given a new value, an "exit" leaves its scope).
  SPP_EXP_FUN auto ReleaseLoans(
    LoanSet &loans, VariableSymbol const &holder) -> void;

  /// End every loan "call" holds while its arguments are checked ("Loan::InCall").
  SPP_EXP_FUN auto ReleaseCallLoans(
    LoanSet &loans, Ast const &call) -> void;

  /// What holds "loan", for an error: its holder's name, or where a call's borrow was made.
  SPP_EXP_FUN auto HeldAt(
    Loan const &loan) -> asts::Site;

  /// The variable "loan" borrows from (its place's root), or null for a placeless borrow.
  SPP_EXP_FUN auto RootOf(
    Loan const &loan) -> VariableSymbol*;

  /// Add "loan". A borrow rooted at a holder of loans (a generator, a closure,
  /// a "GenOnce" frame, a borrow binding) reaches what that holder borrows, so
  /// its holder holds those loans too, made as "loan" is (yielded):
  /// held through a chain of holders, each holds what all below it borrow.
  SPP_EXP_FUN auto Lend(
    LoanSet &loans, Loan loan) -> void;

  /// Give "to" a copy of every loan "from" holds, which keeps its own: "to"
  /// took a part of what "from" holds, which may carry any of the borrows.
  /// A yield's part is still the yield's, ended by the next "res".
  SPP_EXP_FUN auto ShareLoans(
    LoanSet &loans, VariableSymbol const &from, VariableSymbol &to) -> void;

  /// Hand every loan "from" holds to "to" (a handle moved into
  /// another name, a yielded borrow moved into another binding, a
  /// future's borrows to the generator "await" produces). A yield
  /// rebound by name is still one, ended by the next "res"; with
  /// "keeps_yields" false, "to" holds it as itself instead (a
  /// closure or future capturing it, which acts when it does).
  SPP_EXP_FUN auto TransferLoans(
    LoanSet &loans, VariableSymbol const &from, VariableSymbol &to,
    bool keeps_yields = true) -> void;

  /// What "from" holds goes to "to" with its value: handed over if that is
  /// "moved" ("TransferLoans"), shared if it is copied ("ShareLoans").
  SPP_EXP_FUN auto FollowValue(
    LoanSet &loans, VariableSymbol const &from, VariableSymbol &to, bool moved,
    bool keeps_yields = true) -> void;

  /// Join "other", the loans held on the path "other_path", into
  /// "into", those on "into_path": a loan held on either is held,
  /// and one held on only one of them is a maybe naming both.
  SPP_EXP_FUN auto JoinLoans(
    LoanSet &into, LoanSet const &other, asts::Site into_path,
    asts::Site other_path) -> void;

  /// Whether two sets hold the same loans, maybes included.
  SPP_EXP_FUN auto SameLoans(
    LoanSet const &lhs, LoanSet const &rhs) -> bool;
}
