module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.loan_utils;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.regions;
import spp.asts.ast;
import spp.asts.identifier_ast;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);

namespace spp::analyse::utils::loan_utils {
  /// What a borrow is compared by across paths: its place (the
  /// root variable and steps, so a shadowed name is another
  /// place), or where it is written if it names none ("&f()"):
  /// two of those are two borrows, even written alike. Each
  /// branch of a "case" builds its own asts, so the same borrow
  /// written in two branches is two pointers but one place.
  using BorrowKey = Variant<regions::Place, Pair<std::size_t, std::size_t>>;

  static auto BorrowKeyOf(
    regions::PlaceAt const &borrow) -> BorrowKey;

  /// A loan, compared across paths: its holder, the place
  /// borrowed, and how.
  static auto KeyOf(
    Loan const &loan) -> Tup<VariableSymbol const*, BorrowKey, bool, bool>;

  /// Give "as"'s holder a copy of each loan "from" holds, reached through
  /// "as"'s place and made as "as" is (yielded): "Lend",
  /// "ShareLoans". With "keeps_yields", a yielded loan's copy is
  /// one too (a part of the yield).
  static auto CopyLoansOf(
    LoanSet &loans, VariableSymbol const &from, Loan const &as, bool keeps_yields = false) -> void;

  /// The loan in "loans" that is "loan", if any.
  static auto FindLoan(
    LoanSet const &loans, Loan const &loan) -> Loan const*;
}

auto spp::analyse::utils::loan_utils::BorrowKeyOf(
  regions::PlaceAt const &borrow) -> BorrowKey {
  return borrow.Of.has_value()
    ? BorrowKey(*borrow.Of)
    : BorrowKey(MakePair(borrow.Site.PosStart(), borrow.Site.PosEnd()));
}

auto spp::analyse::utils::loan_utils::KeyOf(
  Loan const &loan) -> Tup<VariableSymbol const*, BorrowKey, bool, bool> {
  return {loan.Holder, BorrowKeyOf(loan.Borrowed), loan.IsMut, loan.Yielded};
}

auto spp::analyse::utils::loan_utils::FindLoan(
  LoanSet const &loans, Loan const &loan) -> Loan const* {
  const auto key = KeyOf(loan);
  for (auto const &x : loans) {
    if (KeyOf(x) == key) { return &x; }
  }
  return nullptr;
}

auto spp::analyse::utils::loan_utils::CopyLoansOf(
  LoanSet &loans, VariableSymbol const &from, Loan const &as, const bool keeps_yields) -> void {
  // Copied by index: appending would move the ones a pointer to them was taken of.
  for (auto i = 0uz, n = loans.size(); i < n; ++i) {
    if (loans[i].Holder != &from) { continue; }
    auto copy = loans[i];
    copy.Borrowed = regions::Reached(copy.Borrowed, as.Borrowed.Of);
    copy.Holder = as.Holder;
    copy.Escaped = false;
    copy.Gained = as.Gained;
    copy.Yielded = as.Yielded or (keeps_yields and copy.Yielded);
    loans.push_back(std::move(copy));
  }
}

/// [CHECKED]
auto spp::analyse::utils::loan_utils::LoansHeldBy(
  LoanSet const &loans, VariableSymbol const &holder) -> Vec<Loan const*> {
  // Get all the escaping borrows whose holder matches the
  // "holder".
  auto out = Vec<Loan const*>();
  for (auto const &loan : loans) {
    if (loan.Holder == &holder) { out.emplace_back(&loan); }
  }
  return out;
}

/// [CHECKED]
auto spp::analyse::utils::loan_utils::ReleaseLoans(
  LoanSet &loans, VariableSymbol const &holder) -> void {
  // Remove and escaping borrows being held by the inputted
  // "holder".
  loans |= genex::actions::remove_if([&](auto const &loan) { return loan.Holder == &holder; });
}

auto spp::analyse::utils::loan_utils::ReleaseCallLoans(
  LoanSet &loans, Ast const &call) -> void {
  loans |= genex::actions::remove_if([&](auto const &loan) { return loan.InCall == &call; });
}

auto spp::analyse::utils::loan_utils::HeldAt(
  Loan const &loan) -> asts::Site {
  return loan.Holder != nullptr ? asts::Site(*loan.Holder->Name) : loan.Borrowed.Site;
}

auto spp::analyse::utils::loan_utils::RootOf(
  Loan const &loan) -> VariableSymbol* {
  return loan.Borrowed.Of.has_value() ? loan.Borrowed.Of->Root : nullptr;
}

auto spp::analyse::utils::loan_utils::Lend(
  LoanSet &loans, Loan loan) -> void {
  if (auto const *const root = RootOf(loan); root != nullptr) { CopyLoansOf(loans, *root, loan); }
  loans.push_back(std::move(loan));
}

auto spp::analyse::utils::loan_utils::KeepLoan(
  LoanSet &loans, Loan const &loan, VariableSymbol &keeper, const bool gained) -> void {
  if (loan.Holder == &keeper or RootOf(loan) == &keeper) { return; }
  auto kept = Loan{.Borrowed = loan.Borrowed, .IsMut = loan.IsMut, .Holder = &keeper, .Gained = gained};
  if (FindLoan(loans, kept) == nullptr) { Lend(loans, std::move(kept)); }
}

auto spp::analyse::utils::loan_utils::ShareLoans(
  LoanSet &loans, VariableSymbol const &from, VariableSymbol &to) -> void {
  CopyLoansOf(loans, from, Loan{.Holder = &to}, true);
}

auto spp::analyse::utils::loan_utils::FollowValue(
  LoanSet &loans, VariableSymbol const &from, VariableSymbol &to, const bool moved, const bool keeps_yields) -> void {
  if (moved) { TransferLoans(loans, from, to, keeps_yields); }
  else { ShareLoans(loans, from, to); }
}

/// [CHECKED]
auto spp::analyse::utils::loan_utils::TransferLoans(
  LoanSet &loans, VariableSymbol const &from, VariableSymbol &to,
  const bool keeps_yields) -> void {
  // For each loan, if the holder is the "from" symbol, remap
  // the holder to the "to" symbol, and clear the "escaped"
  // flag. A yield rebound by name ("let y = r") is
  // still the yield. One moved into a closure or a future
  // ("$0 = g.res()" captured by a future) is held by what took
  // it: it acts as "to" does, not only when used.
  for (auto &loan : loans) {
    if (loan.Holder != &from) { continue; }
    loan.Holder = &to;
    loan.Escaped = false;
    loan.Yielded = loan.Yielded and keeps_yields;
  }
}

/// [CHECKED]
auto spp::analyse::utils::loan_utils::JoinLoans(
  LoanSet &into, LoanSet const &other, const asts::Site into_path,
  const asts::Site other_path) -> void {
  // A loan held on either path is held after them; one held on
  // only one of them is held maybe.
  const auto here = PathsDisagree{.First = into_path, .Other = other_path};

  // Iterate each loan for "into", and check for state agreement
  // (joined result), or a disagreement.
  for (auto &loan : into) {
    // Look for the load in the "other" list. If it is not
    // present, then it is a disagreement: "maybe".
    const auto match = FindLoan(other, loan);
    if (match == nullptr) {
      if (not loan.Maybe.has_value() and not loan.Gained) { loan.Maybe = here; }
    }

    // Otherwise, copy over critical information for the memory
    // integrity,
    else {
      if (not loan.Maybe.has_value()) { loan.Maybe = match->Maybe; }
      if (not loan.Conflict.has_value()) { loan.Conflict = match->Conflict; }
      loan.Escaped = loan.Escaped or match->Escaped;
    }
  }

  // Then, get the loans from the other list, and if they are
  // not in the "into" list, then they are unique, so set them
  // to "maybe" loaned, and add them to "into".
  for (auto const &loan : other) {
    if (FindLoan(into, loan) != nullptr) { continue; }
    auto added = loan;
    if (not added.Maybe.has_value() and not added.Gained) { added.Maybe = here; }
    into.emplace_back(std::move(added));
  }
}

/// [CHECKED]
auto spp::analyse::utils::loan_utils::SameLoans(
  LoanSet const &lhs, LoanSet const &rhs) -> bool {
  // A function to transform each loan into a key of unique
  // and critical information.
  const auto keys = [](LoanSet const &loans) {
    auto out = loans
      | genex::views::transform([](auto const &x) {
        return MakePair(KeyOf(x), Tup<bool, bool, bool>(x.Maybe.has_value(), x.Conflict.has_value(), x.Escaped));
      })
      | genex::to<Vec>();
    genex::actions::sort(out);
    return out;
  };

  // Check if the keys match.
  return keys(lhs) == keys(rhs);
}
