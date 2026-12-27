module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.memory_state;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.regions;
import spp.asts.ast;
import spp.asts.identifier_ast;
import spp.utils.ice;
import spp.utils.ptr;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);

namespace spp::analyse::utils::memory_state {
  /// "state" of "sym" with every owned part taken off it, settled
  /// into a whole move (the first part's move as the witness).
  static auto SettleFullyTaken(
    MemoryState state, VariableSymbol const &sym,
    Scope const &scope) -> MemoryState;

  /// What a borrow is compared by across paths: its place (the
  /// root variable and steps, so a shadowed name is another
  /// place), or what it was written as if it names none. Each
  /// branch of a "case" builds its own asts, so the same borrow
  /// written in two branches is two pointers but one place.
  using BorrowKey = Variant<regions::Place, Str>;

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

  /// A symbol no lookup finds, to hold what a value given to "like" borrows:
  /// of its name (for errors) and type. None without a "like".
  static auto HiddenHolder(
    Scope const &scope, VariableSymbol const *like) -> VariableSymbol*;

  /// The loan in "loans" that is "loan", if any.
  static auto FindLoan(
    LoanSet const &loans, Loan const &loan) -> Loan const*;

  /// Whether "parts" holds "part": the same place ("PartMovedBy"
  /// records none without one).
  static auto HoldsPart(
    Vec<regions::PlaceAt> const &parts, regions::PlaceAt const &part) -> bool;

  /// Forget what was taken out of "state", or apart, on any path: it holds
  /// a fresh value, or none.
  static auto ClearParts(
    MemoryState &state) -> void;

  /// Record "part" as maybe moved, between "paths", unless
  /// it already is.
  static auto AddMaybePart(
    Vec<MaybeMovedPart> &maybe, regions::PlaceAt const &part,
    PathsDisagree const &paths) -> void;
}

auto spp::analyse::utils::memory_state::BorrowKeyOf(
  regions::PlaceAt const &borrow) -> BorrowKey {
  return borrow.Of.has_value()
    ? BorrowKey(*borrow.Of)
    : BorrowKey(borrow.Site->ToString());
}

auto spp::analyse::utils::memory_state::KeyOf(
  Loan const &loan) -> Tup<VariableSymbol const*, BorrowKey, bool, bool> {
  return {loan.Holder, BorrowKeyOf(loan.Borrowed), loan.IsMut, loan.Yielded};
}

auto spp::analyse::utils::memory_state::FindLoan(
  LoanSet const &loans, Loan const &loan) -> Loan const* {
  const auto key = KeyOf(loan);
  for (auto const &x : loans) {
    if (KeyOf(x) == key) { return &x; }
  }
  return nullptr;
}

auto spp::analyse::utils::memory_state::HiddenHolder(
  Scope const &scope, VariableSymbol const *const like) -> VariableSymbol* {
  auto *const flow = FlowOf(scope);
  if (flow == nullptr or like == nullptr) { return nullptr; }
  auto const &holder = flow->Holders.emplace_back(MakeShared<VariableSymbol>(*like));
  holder->Kind = scopes::VariableKind::Temporary;
  return holder.get();
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::HoldsPart(
  Vec<regions::PlaceAt> const &parts, regions::PlaceAt const &part) -> bool {
  return genex::any_of(parts, [&](auto const &x) { return *x.Of == *part.Of; });
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::AddMaybePart(
  Vec<MaybeMovedPart> &maybe, regions::PlaceAt const &part,
  PathsDisagree const &paths) -> void {
  if (genex::any_of(maybe, [&](auto const &x) { return *x.Part.Of == *part.Of; })) { return; }
  maybe.emplace_back(MaybeMovedPart{.Part = part, .Paths = paths});
}

auto spp::analyse::utils::memory_state::ClearParts(
  MemoryState &state) -> void {
  state.MaybeInit = Nullopt;
  state.PartialMoves.clear();
  state.MaybePartialMoves.clear();
  state.TakenApart.clear();
}

SPP_MOD_BEGIN
auto spp::analyse::utils::memory_state::MemoryState::InitializedBy(
  Ast const &ast)
  -> void {
  // Set the initialisation asts, and clean the "moved" ast.
  // This state has been "given" a value.
  AstInitialization = &ast;
  AstLastInitialization = &ast;
  AstMoved = nullptr;
  Given = true;
  ClearParts(*this);
}

auto spp::analyse::utils::memory_state::MemoryState::MovedBy(
  Ast const &ast) -> void {
  // Bind the move to the field, and clear the initialisation
  // ast too.
  AstMoved = &ast;
  AstInitialization = nullptr;
  ClearParts(*this);
}

auto spp::analyse::utils::memory_state::MemoryState::PartMovedBy(
  regions::PlaceAt const &part) -> void {
  // A partial move is of an attribute chain rooted at a symbol,
  // which always has a place: one without is a bug upstream.
  if (not part.Of.has_value()) { Ice(*part.Site, "a partial move with no place"); }

  // Taken on every path from here, so whatever the paths
  // before took inside it no longer matters.
  MaybePartialMoves |= genex::actions::remove_if([&](auto const &maybe) {
    return regions::Relate(*part.Of, *maybe.Part.Of) == regions::MemRegionRelation::Contains;
  });
  PartialMoves.emplace_back(part);
}

auto spp::analyse::utils::memory_state::MemoryState::TakenApartAt(
  regions::PlaceAt const &place) -> void {
  if (not place.Of.has_value()) { Ice(*place.Site, "a destructure took apart no place"); }
  if (not HoldsPart(TakenApart, place)) { TakenApart.emplace_back(place); }
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::MemoryState::RemovePartialMoves(
  regions::Place const &written) -> void {
  // A partial move is written over if what is written is its
  // place.
  const auto is_written = [&](regions::PlaceAt const &move) {
    return *move.Of == written;
  };

  // Filter off the partial moves that are written. Do the
  // same for the "maybe partially moved" values too.
  PartialMoves |= genex::actions::remove_if(is_written);
  MaybePartialMoves |= genex::actions::remove_if(
    [&](auto const &maybe) { return is_written(maybe.Part); });

  // A part written over whole is a fresh value: nothing in it is
  // taken apart any more.
  TakenApart |= genex::actions::remove_if([&](auto const &place) {
    return *place.Of == written or regions::Relate(written, *place.Of) == regions::MemRegionRelation::Contains;
  });
}

spp::analyse::utils::memory_state::BodyFlow::BodyFlow(
  Scope const &body) :
  _Body(&body),
  _Outer(std::exchange(body.Flow, MakeShared<FlowState>())) {
}

spp::analyse::utils::memory_state::BodyFlow::~BodyFlow() {
  _Body->Flow = std::move(_Outer);
}

auto spp::analyse::utils::memory_state::MemoryInfo::Clone() const
  -> Unique<MemoryInfo> {
  return MakeUnique<MemoryInfo>(*this);
}

spp::analyse::utils::memory_state::ValueBuild::ValueBuild(
  Scope const &scope) :
  _Flow(FlowOf(scope)) {
  if (_Flow != nullptr) { _First = _Flow->InBuilds.size(); }
}

spp::analyse::utils::memory_state::ValueBuild::~ValueBuild() {
  // Built: its parts are its own. If it is a part of another value,
  // it is a temporary moved into that, whole.
  if (_Flow != nullptr) { _Flow->InBuilds.erase(_Flow->InBuilds.begin() + static_cast<std::ptrdiff_t>(_First), _Flow->InBuilds.end()); }
}

spp::analyse::utils::memory_state::HeldValue::HeldValue(
  Scope const &scope, VariableSymbol *const holder, const bool hidden, Ast const &into,
  VariableSymbol const *const replaces, const bool leaves) :
  Holder(holder),
  Into(&into),
  Replaces(replaces),
  Leaves(leaves),
  _Flow(FlowOf(scope)),
  _Hidden(hidden) {
  if (_Flow != nullptr) { _Flow->Values.emplace_back(this); }
}

spp::analyse::utils::memory_state::HeldValue::~HeldValue() {
  if (_Flow == nullptr) { return; }
  _Flow->Values.pop_back();

  // Nothing took what a hidden holder still holds.
  if (_Hidden and Holder != nullptr) { ReleaseLoans(_Flow->Loans, *Holder); }
}

auto spp::analyse::utils::memory_state::HeldValue::Of(
  Scope const &scope, VariableSymbol *const binding, Ast const &into) -> HeldValue {
  return HeldValue(scope, binding, false, into, nullptr, false);
}

auto spp::analyse::utils::memory_state::HeldValue::For(
  Scope const &scope, VariableSymbol const *const target, const bool whole, Ast const &into) -> HeldValue {
  return HeldValue(scope, HiddenHolder(scope, target), true, into, whole ? target : nullptr, false);
}

auto spp::analyse::utils::memory_state::HeldValue::Inside(
  Scope const &scope, HeldValue const *const outer, Ast const &at) -> HeldValue {
  if (outer == nullptr) { return HeldValue(scope, nullptr, true, at, nullptr, false); }
  return HeldValue(scope, HiddenHolder(scope, outer->Holder), true, *outer->Into, nullptr, outer->Leaves);
}

auto spp::analyse::utils::memory_state::HeldValue::Leaving(
  Scope const &scope, Ast const &into) -> HeldValue {
  return HeldValue(scope, nullptr, true, into, nullptr, true);
}

auto spp::analyse::utils::memory_state::HeldValue::PassTo(
  VariableSymbol &to) const -> void {
  if (_Flow != nullptr and Holder != nullptr) { TransferLoans(_Flow->Loans, *Holder, to); }
}

SPP_MOD_END

auto spp::analyse::utils::memory_state::JoinedSymbols(
  Scope const &scope, const Span<VariableSymbol* const> extra) -> Vec<VariableSymbol*> {
  // Left out, as their state never changes from here: a constant or a
  // function's mock (module-level), and a hidden temporary already
  // ended (wholly moved: nothing can name one again). Temporaries and
  // mocks were 97% of a join's symbols (std: 117 on average). The
  // lookup can reach one symbol by more than one route.
  auto const *const flow = FlowOf(scope);
  const auto changes = [&](VariableSymbol const &sym) {
    if (sym.Kind == scopes::VariableKind::Constant or sym.Kind == scopes::VariableKind::FnMock) { return false; }
    if (sym.Kind != scopes::VariableKind::Temporary or flow == nullptr) { return true; }
    const auto found = flow->States.find(&sym);
    return found == flow->States.end() or found->second.AstMoved == nullptr or found->second.MaybeInit.has_value();
  };
  auto out = Vec<VariableSymbol*>();
  auto seen = Set<VariableSymbol const*>();
  const auto add = [&](VariableSymbol *sym) { if (seen.insert(sym).second) { out.emplace_back(sym); } };
  for (auto *const sym : scope.GetAllVarSymbols()) { if (changes(*sym)) { add(sym); } }
  if (flow != nullptr) {
    for (auto const &[sym, _] : flow->States) { if (changes(*sym)) { add(const_cast<VariableSymbol*>(sym)); } }
  }
  for (auto *const sym : extra) { add(sym); }
  return out;
}

auto spp::analyse::utils::memory_state::SnapshotSymbols(
  Vec<VariableSymbol*> const &syms, Scope const &scope) -> ScopeSnapshot {
  // Each symbol gets its entry in the flow first ("StateOf" adds one for a symbol not yet touched), so the copy holds
  // every one of them.
  for (const auto sym : syms) { StateOf(scope, *sym); }
  return SnapshotFlow(scope);
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::SnapshotFlow(
  Scope const &scope) -> ScopeSnapshot {
  // Copy the symbols' states and the loans from the scope's
  // "flow": snapshots are only taken inside a body ("case"
  // branches, loops, edges), so there is always one.
  auto out = ScopeSnapshot();
  out.Flow = FlowOf(scope);
  SPP_ASSERT(out.Flow != nullptr);
  out.States = out.Flow->States;
  out.Loans = out.Flow->Loans;
  return out;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::RestoreSnapshot(
  ScopeSnapshot const &snapshot) -> void {
  // Every symbol state and loan goes back (not the walk's loop
  // bookkeeping).
  snapshot.Flow->States = snapshot.States;
  snapshot.Flow->Loans = snapshot.Loans;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::Join(
  MemoryState &into, MemoryState const &other, Opt<Ast&> into_path, Opt<Ast&> other_path) -> void {
  // A path that already disagreed within itself (a "case"
  // nested in it) still disagrees once it meets the others.
  const auto here = PathsDisagree{.First = ToPtr(into_path), .Other = ToPtr(other_path)};
  if (not into.MaybeInit) { into.MaybeInit = other.MaybeInit; }
  for (auto const &maybe : other.MaybePartialMoves) {
    AddMaybePart(into.MaybePartialMoves, maybe.Part, maybe.Paths);
  }

  // The "into" state is "maybe initialised" if there is a
  // mismatch in the initialisation or move state in the
  // two states.
  if ((into.AstInitialization == nullptr) != (other.AstInitialization == nullptr)
    or (into.AstMoved == nullptr) != (other.AstMoved == nullptr)) {
    into.MaybeInit = here;
  }

  // The partial moves are lists so need a 2-way check on
  // existing on one side and not the other. Add the unique
  // parts from the "other" state, then remove states found
  // in both, leaving uniquely "into" or "other" states.
  for (auto const &part : other.PartialMoves) {
    if (HoldsPart(into.PartialMoves, part)) { continue; }
    AddMaybePart(into.MaybePartialMoves, part, here);
  }
  into.PartialMoves |= genex::actions::remove_if([&](auto const &part) {
    if (HoldsPart(other.PartialMoves, part)) { return false; }
    AddMaybePart(into.MaybePartialMoves, part, here);
    return true;
  });

  // Taken apart on one path and not the other, the value's own
  // "drop" may or may not run: the paths disagree, so each path
  // drops what it holds before they meet.
  const auto apart_key = [](auto const &list) {
    auto out = list | genex::views::transform([](auto const &x) { return *x.Of; }) | genex::to<Vec>();
    genex::actions::sort(out);
    return out;
  };
  if (apart_key(into.TakenApart) != apart_key(other.TakenApart)) { into.MaybeInit = here; }

  // An immutable given its value on any path cannot be given
  // another. The "given" is the initial initialisation so
  // from one path at least.
  into.Given = into.Given or other.Given;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::SameShape(
  MemoryState const &lhs, MemoryState const &rhs) -> bool {
  const auto parts = [](auto const &list, auto const &part_of) {
    // The parts of the elements in the list, by place,
    // transformed against the "part_of" extractor.
    auto out = list
      | genex::views::transform([&](auto const &x) { return BorrowKeyOf(part_of(x)); })
      | genex::to<Vec>();
    genex::actions::sort(out);
    return out;
  };

  // Define the transformation functions for different
  // place types.
  const auto self = [](regions::PlaceAt const &x) -> regions::PlaceAt const& { return x; };
  const auto maybe_part = [](MaybeMovedPart const &x) -> regions::PlaceAt const& { return x.Part; };

  // Compare all the different parts of the state objects.
  return (lhs.AstInitialization == nullptr) == (rhs.AstInitialization == nullptr)
    and (lhs.AstMoved == nullptr) == (rhs.AstMoved == nullptr)
    and lhs.MaybeInit.has_value() == rhs.MaybeInit.has_value()
    and parts(lhs.PartialMoves, self) == parts(rhs.PartialMoves, self)
    and parts(lhs.MaybePartialMoves, maybe_part) == parts(rhs.MaybePartialMoves, maybe_part)
    and parts(lhs.TakenApart, self) == parts(rhs.TakenApart, self);
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::FlowOf(
  Scope const &scope) -> FlowState* {
  // Move up through a scopes ancestors, until a flow is found, starting in the
  // given scope. Outside any body there is none.
  for (auto at = &scope; at != nullptr; at = at->Parent) {
    if (at->Flow != nullptr) { return at->Flow.get(); }
  }
  return nullptr;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::StateOf(
  Scope const &scope, VariableSymbol const &sym) -> MemoryState& {
  // Get the "flow" from the scope, and either get the symbols cached state, or
  // look it up in the flow. The flow is nullptr when we aren't in a function/
  // body.
  const auto flow = FlowOf(scope);
  if (flow == nullptr) { return *sym.MemInfo; }
  if (const auto found = flow->States.find(&sym); found != flow->States.end()) {
    return found->second;
  }

  // Otherwise, emplace a copy of the symbols state into the "flow", and return
  // the copied state as a reference.
  return flow->States.emplace(
    &sym, static_cast<MemoryState const&>(*sym.MemInfo)).first->second;
}

/// [CHECKED] - Fallbacks & simplify?
auto spp::analyse::utils::memory_state::StateIn(
  ScopeSnapshot const &snapshot, VariableSymbol const &sym) -> MemoryState {
  // Look for the symbol in the snapshot. One the flow had not
  // touched when it was taken is still in its state as declared,
  // which is what "StateOf" would have started its entry from.
  const auto found = snapshot.States.find(&sym);
  return found != snapshot.States.end()
    ? found->second
    : static_cast<MemoryState const&>(*sym.MemInfo);
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::LoansOf(
  Scope const &scope) -> LoanSet& {
  // Loans are only read in Stage 8, which walks bodies (a "cmp"
  // statement's value is one of its own), so there is always a flow.
  const auto flow = FlowOf(scope);
  SPP_ASSERT(flow != nullptr);
  return flow->Loans;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::LoansHeldBy(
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
auto spp::analyse::utils::memory_state::ReleaseLoans(
  LoanSet &loans, VariableSymbol const &holder) -> void {
  // Remove and escaping borrows being held by the inputted
  // "holder".
  loans |= genex::actions::remove_if([&](auto const &loan) { return loan.Holder == &holder; });
}

auto spp::analyse::utils::memory_state::ReleaseCallLoans(
  LoanSet &loans, Ast const &call) -> void {
  loans |= genex::actions::remove_if([&](auto const &loan) { return loan.InCall == &call; });
}

auto spp::analyse::utils::memory_state::HeldAt(
  Loan const &loan) -> Ast const* {
  return loan.Holder != nullptr ? static_cast<Ast const*>(loan.Holder->Name.get()) : loan.Borrowed.Site;
}

auto spp::analyse::utils::memory_state::RootOf(
  Loan const &loan) -> VariableSymbol* {
  return loan.Borrowed.Of.has_value() ? loan.Borrowed.Of->Root : nullptr;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::TransferLoans(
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

auto spp::analyse::utils::memory_state::CopyLoansOf(
  LoanSet &loans, VariableSymbol const &from, Loan const &as, const bool keeps_yields) -> void {
  // Copied by index: appending would move the ones a pointer to them was taken of.
  for (auto i = 0uz, n = loans.size(); i < n; ++i) {
    if (loans[i].Holder != &from) { continue; }
    auto copy = loans[i];
    copy.Borrowed = regions::Reached(copy.Borrowed, as.Borrowed.Of);
    copy.Holder = as.Holder;
    copy.Escaped = false;
    copy.Yielded = as.Yielded or (keeps_yields and copy.Yielded);
    loans.push_back(std::move(copy));
  }
}

auto spp::analyse::utils::memory_state::Lend(
  LoanSet &loans, Loan loan) -> void {
  if (auto const *const root = RootOf(loan); root != nullptr) { CopyLoansOf(loans, *root, loan); }
  loans.push_back(std::move(loan));
}

auto spp::analyse::utils::memory_state::ShareLoans(
  LoanSet &loans, VariableSymbol const &from, VariableSymbol &to) -> void {
  CopyLoansOf(loans, from, Loan{.Holder = &to}, true);
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::JoinLoans(
  LoanSet &into, LoanSet const &other, Opt<Ast&> into_path,
  Opt<Ast&> other_path) -> void {
  // A loan held on either path is held after them; one held on
  // only one of them is held maybe.
  const auto here = PathsDisagree{.First = ToPtr(into_path), .Other = ToPtr(other_path)};

  // Iterate each loan for "into", and check for state agreement
  // (joined result), or a disagreement.
  for (auto &loan : into) {
    // Look for the load in the "other" list. If it is not
    // present, then it is a disagreement: "maybe".
    const auto match = FindLoan(other, loan);
    if (match == nullptr) {
      if (not loan.Maybe.has_value()) { loan.Maybe = here; }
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
    if (not added.Maybe.has_value()) { added.Maybe = here; }
    into.emplace_back(std::move(added));
  }
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::SameLoans(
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

auto spp::analyse::utils::memory_state::JoinAll(
  Vec<Pair<MemoryState, Ast*>> paths, VariableSymbol const &sym,
  Scope const &scope) -> MemoryState {
  // Moved whole on a path, or on one of the paths an earlier join met.
  const auto moved_whole = genex::any_of(paths, [](auto const &path) {
    return path.first.AstMoved != nullptr or path.first.MaybeInit.has_value();
  });
  if (moved_whole) {
    for (auto &path : paths) { path.first = SettleFullyTaken(std::move(path.first), sym, scope); }
  }
  auto joined = paths.front().first;
  for (auto const &[state, path] : paths | genex::views::drop(1)) {
    Join(joined, state, FromPtr(paths.front().second), FromPtr(path));
  }
  return joined;
}

/// [CHECKED]
auto spp::analyse::utils::memory_state::SettleFullyTaken(
  MemoryState state, VariableSymbol const &sym,
  Scope const &scope) -> MemoryState {
  // If the state is not marked as initialized, or the partial
  // moves are empty, it is settled so return the state as it
  // is.
  if (state.AstInitialization == nullptr
    or state.PartialMoves.empty()
    or sym.Type == nullptr) {
    return state;
  }

  // If the type is copyable, it can't be moved anyway, so
  // return the state as it is too.
  const auto type = sym.TypeRefIn(scope);
  if (not type.IsMoveOnly()) {
    return state;
  }

  // Build a "place" for the provided symbol, with no steps.
  // This represents the entire symbol. If this place has
  // been consumed, then the state is settled.
  const auto whole = regions::Place{.Root = const_cast<VariableSymbol*>(&sym), .Steps = {}};
  if (not regions::RegionConsumed(whole, type, scope, state.PartialMoves)) { return state; }

  // Otherwise, set the state to "moved" (using the first
  // partial move as the site), clear the partial moves,
  // and reset the initialisation.
  state.AstMoved = state.PartialMoves.front().Site;
  state.AstInitialization = nullptr;
  state.PartialMoves.clear();
  return state;
}
