module;
#include <spp/macros.hpp>

export module spp.analyse.utils.memory_state;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.regions;
import spp.asts.site;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::memory_state, struct BodyFlow);
use(spp::analyse::utils::memory_state, struct BuildPart);
use(spp::analyse::utils::memory_state, struct FlowState);
use(spp::analyse::utils::memory_state, struct HeldValue);
use(spp::analyse::utils::memory_state, struct LoopEdge);
use(spp::analyse::utils::memory_state, struct LoopFrame);
use(spp::analyse::utils::memory_state, struct MemoryInfo);
use(spp::analyse::utils::memory_state, struct MemoryState);
use(spp::analyse::utils::memory_state, struct ScopeSnapshot);
use(spp::analyse::utils::memory_state, struct ValueBuild);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct LoopControlFlowStatementAst);
use(spp::asts, struct TypeAst);

namespace spp::analyse::utils::memory_state {
  /// A part moved off a symbol on some of the paths that met, and not on
  /// others. Stores the part (as a place), and the path disagreement info.
  SPP_EXP_CLS struct MaybeMovedPart {
    regions::PlaceAt Part;
    loan_utils::PathsDisagree Paths;
  };
}

/// The part of a symbol's memory information that branch analysis saves and
/// restores, including what initialised/moved it, partial moves, borrows etc.
/// Where paths meet (the branches of a "case", the ways out of a loop) their
/// states are joined. What they agree on is kept, and what only some of them
/// did is a "maybe", holding the paths that disagreed. The "maybe" states are
/// typically allowed until the corresponding symbol is read from.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::MemoryState {
  /// The ast that initialised this value (the site). Moving the value clears
  /// it, so the initialisation and moved state are mutually exclusive.
  asts::Site AstInitialization;

  /// The ast that moved this value (the site). Initialising the value clears
  /// it, so the moved and initialisation state are mutually exclusive.
  asts::Site AstMoved;

  /// The value is held on some of the paths that met and not on others, such as
  /// being initialised on one, and moved or never given a value on another.
  Opt<loan_utils::PathsDisagree> MaybeInit;

  /// The list of partial moves taken from the symbol that this memory info is
  /// attached to, on every path. For the symbol "a", the partial move "a.b"
  /// would be in this list. The place and move-site is stored.
  Vec<regions::PlaceAt> PartialMoves;

  /// The list of partial moves that occur on some paths but not others. Each
  /// "MaybePartialMove" stores the "PlaceAt" partial move, and the paths that
  /// this is disagreed on.
  Vec<MaybeMovedPart> MaybePartialMoves;

  /// The places that a destructure took apart, preventing the outer "drop" from
  /// being run. For "let P(a, ..) = x", "x" has been taken apart, so we don't
  /// run "drop" for it. This can be done for inner (nested) destructures too.
  Vec<regions::PlaceAt> TakenApart;

  /// A value has been given to the symbol, on some path, once or more, since it
  /// was declared (an immutable one cannot be given more than once),
  /// irrespective of whether it still holds it.
  bool Given = false;

  /// Where the value was last given, kept when it is moved (unlike the field
  /// "AstInitialization"), allowing a use-after-move error can point at it. A
  /// declaration without a value sets it to the name.
  asts::Site AstLastInitialization;

  /// Set the initialisation marker, reset the moved marker, clear the partial
  /// move list, and mark the value given.
  auto InitializedBy(asts::Site by) -> void;

  /// Set the moved marker, reset the initialisation marker. A whole move also
  /// takes every part, so the partial moves go.
  auto MovedBy(asts::Site by) -> void;

  /// Record "part" taken off the value on this path (a partial move); any
  /// maybe-taken part inside it is settled.
  auto PartMovedBy(regions::PlaceAt const &part) -> void;

  /// Record "place" taken apart by a destructure.
  auto TakenApartAt(regions::PlaceAt const &place) -> void;

  /// Remove a specific partial move from the partial move list. This is used
  /// when part of the object is re-assigned. Once the vector is empty, no part
  /// can be inconsistently moved either.
  auto RemovePartialMoves(regions::Place const &written) -> void;
};

/// What a symbol carries about its memory. This includes the state as declared
/// (initialisation and move information), as-well as the borrow information.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::MemoryInfo : MemoryState {
  /// Where this symbol was declared as a borrow (its convention, or the type
  /// naming one), or nullptr for a symbol that owns its value.
  Ast const *AstBorrowed = nullptr;

  /// Clone the entire memory information struct for when a symbol is cloned
  /// (returns a unique pointer).
  SPP_ATTR_NODISCARD auto Clone() const -> Unique<MemoryInfo>;
};

/// A saved state, put back by "RestoreSnapshot": a copy of every symbol
/// state and loan in the body's flow (not its loop bookkeeping, which belongs
/// to the walk, not to a path). Only taken inside a body: "case" branches and
/// loops are the paths it saves.
///
/// "Flow" is the flow it was taken from and restores into.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::ScopeSnapshot {
  FlowState *Flow = nullptr;
  StableMap<VariableSymbol const*, MemoryState> States;
  loan_utils::LoanSet Loans;
};

/// One way a "skip" or an "exit" leaves a loop's body: the statement
/// (which the loop's join hands the drops of its edge), the token it
/// is at (where the edge is named), and memory there, taken with the
/// loans of the scopes it leaves released.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::LoopEdge {
  asts::LoopControlFlowStatementAst *Stmt = nullptr;
  asts::Site At;
  ScopeSnapshot State;
};

/// A loop being checked, as one pass over its body leaves it: each
/// "skip" that continues it ("exit skip" continues the loop one back),
/// a way into the next iteration beside the body's end that the loop
/// joins into the state that iteration begins with; and each "exit"
/// that leaves it ("exit exit" leaves the loop two back), which the
/// loop joins into the state after it.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::LoopFrame {
  Vec<LoopEdge> Skips;
  Vec<LoopEdge> Exits;

  /// How many parts "FlowState::InBuilds" held as the pass began: a way out
  /// of the loop gives up the values being built since, not those around it.
  std::size_t FirstBuild = 0;

  /// As "FirstBuild", for "FlowState::Values" and "FlowState::Calls".
  std::size_t FirstValue = 0;
  std::size_t FirstCall = 0;

  /// What the loop's own value goes into, which an "exit" gives its value to.
  HeldValue const *Value = nullptr;
};

/// A part moved into a value being built, by the ast that names or makes it,
/// and its type: that value holds it, as it would a temporary.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::BuildPart {
  Ast const *Value = nullptr;
  Shared<TypeRef const> Type;
};

/// The memory state of one function (or closure) body. This includes each
/// symbol it has touched, and the loans held. It lives on the body's outermost
/// scope while the memory check walks the body; a path is a copy of it, and
/// paths meet by joining copies.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::FlowState {
  StableMap<VariableSymbol const*, MemoryState> States;
  loan_utils::LoanSet Loans;
  Vec<LoopFrame> Loops;

  /// Every part of the values being built so far, in order ("ValueBuild").
  Vec<BuildPart> InBuilds;

  /// Every value being worked out, outermost first ("HeldValue").
  Vec<HeldValue const*> Values;

  /// Every call an argument of is being checked, outermost first: what it holds
  /// ("Loan::InCall") ends with it, or with a way out that never makes it.
  Vec<Ast const*> Calls;

  /// The hidden holders made in this body: a saved state may name one after its
  /// value is done.
  Vec<Shared<VariableSymbol>> Holders;
};

/// The value of a "let", an assignment, a "ret" or an "exit", while it is
/// worked out ("CompilerMetaData::Value"). What it borrows is lent to its
/// holder, and passes to what takes it once it is done; a way out before then
/// ends those loans, and leaves what it was for as it was.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::HeldValue {
  /// What a "let" declares: the binding itself holds the value's loans, as
  /// nothing can name it yet.
  static auto Of(Scope const &scope, VariableSymbol *binding, asts::Site into) -> HeldValue;

  /// What an assignment gives "target": the "whole" of it, which holds its old
  /// loans until then, or a part.
  static auto For(Scope const &scope, VariableSymbol const *target, bool whole, asts::Site into) -> HeldValue;

  /// What an "exit" gives its loop, whose value goes into "outer".
  static auto Inside(Scope const &scope, HeldValue const *outer, asts::Site at) -> HeldValue;

  /// What an argument, a value of "type", gives its call, which hands it on
  /// once it runs ("call_loans::CallLoans").
  static auto Given(Scope &scope, Shared<asts::TypeAst> type, asts::Site into) -> HeldValue;

  /// What a "ret" returns: it may not hold a loan of the frame it leaves.
  static auto Leaving(Scope const &scope, asts::Site into) -> HeldValue;

  ~HeldValue();
  HeldValue(HeldValue const &) = delete;
  auto operator=(HeldValue const &) -> HeldValue& = delete;

  /// Hand what the value holds to "to", which takes it.
  auto PassTo(VariableSymbol &to) const -> void;

  /// What holds the value's loans, if anything can.
  VariableSymbol *Holder;

  /// Where the value goes, for errors.
  asts::Site Into;

  /// What it is given to in place of another value, whose loans end then.
  VariableSymbol const *Replaces = nullptr;

  /// Whether it leaves the function.
  bool Leaves = false;

private:
  HeldValue(
    Scope const &scope, VariableSymbol *holder, bool hidden, asts::Site into, VariableSymbol const *replaces,
    bool leaves);

  FlowState *_Flow;
  bool _Hidden;
};

/// A value being built from others, while its parts are checked: a call's
/// arguments, an object, a tuple or an array, the values of an assignment. Each
/// part is moved in as it is reached ("mem_utils::MoveIntoBuild"), and held in
/// "FlowState::InBuilds" until all are.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::ValueBuild {
  explicit ValueBuild(Scope const &scope);
  ~ValueBuild();
  ValueBuild(ValueBuild const &) = delete;
  auto operator=(ValueBuild const &) -> ValueBuild& = delete;

private:
  FlowState *_Flow;
  std::size_t _First = 0;
};

/// An RAII guard that sets the flow in a scope to a new flow
/// state object, and replaces it again on destruction. This
/// is used whilst the memory check does its walk.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::BodyFlow {
  explicit BodyFlow(Scope const &body);
  ~BodyFlow();
  BodyFlow(BodyFlow const &) = delete;
  auto operator=(BodyFlow const &) -> BodyFlow& = delete;

private:
  Scope const *_Body;
  Shared<FlowState> _Outer;
};

namespace spp::analyse::utils::memory_state {
  /// Join "other", a symbol's state on the path "other_path", into
  /// "into", its state on "into_path", the path carried on. What
  /// the two agree on stays; what only one of them did becomes a
  /// "maybe" naming both paths. Nothing is raised here: a later
  /// use of the symbol throws an error.
  SPP_EXP_FUN auto Join(
    MemoryState &into, MemoryState const &other, asts::Site into_path,
    asts::Site other_path) -> void;

  /// The states of "sym" on the paths that meet, joined into the
  /// first ("Join"), each given with its path. A value fully taken
  /// apart on a path is consumed, so where another path moved it
  /// whole, the two agree: it is settled into a whole move first.
  /// Only then: paths that all took its parts keep them, so a part
  /// written back after the join is put back, not written into a
  /// moved value. "scope" is where the symbol's type resolves.
  SPP_EXP_FUN auto JoinAll(
    Vec<Pair<MemoryState, asts::Site>> paths, VariableSymbol const &sym,
    Scope const &scope) -> MemoryState;

  /// Whether two states of a symbol agree on everything a later
  /// use is checked against: held or not, the parts taken (each
  /// by place), the maybes. Where they were written is not
  /// compared, so two passes over a loop body that did the same
  /// thing agree.
  SPP_EXP_FUN auto SameShape(
    MemoryState const &lhs, MemoryState const &rhs) -> bool;

  /// The flow of the body "scope" is in: the one on the nearest enclosing scope
  /// that has one ("BodyFlow"), if any.
  SPP_EXP_FUN auto FlowOf(Scope const &scope) -> FlowState*;

  /// The memory state of "sym" where "scope" is: its entry in the body's flow
  /// (made from its state as declared on first touch), or, outside any body,
  /// the symbol's own. That is its state as declared: what "DeclareNames" (comp
  /// symbols) and analysis (declarations) write, and what a module-level "cmp"
  /// statement's memory check reads.
  SPP_EXP_FUN auto StateOf(
    Scope const &scope, VariableSymbol const &sym) -> MemoryState&;

  /// The state of "sym" in "snapshot", or its state as declared if the flow
  /// had not touched it.
  SPP_EXP_FUN auto StateIn(
    ScopeSnapshot const &snapshot, VariableSymbol const &sym) -> MemoryState;

  /// The loans held in the body "scope" is in.
  SPP_EXP_FUN auto LoansOf(
    Scope const &scope) -> loan_utils::LoanSet&;

  /// The symbols a join after a "case" or a loop is over: those visible at
  /// "scope", every one its body's flow has touched (one hidden by a
  /// shadowing "let" included), then "extra"; each once, in that order.
  /// Not those whose state cannot change any more: constants, function
  /// mocks, and temporaries already ended (an "extra" is always kept).
  SPP_EXP_FUN auto JoinedSymbols(
    Scope const &scope, Span<VariableSymbol* const> extra = {}) -> Vec<VariableSymbol*>;

  /// "SnapshotFlow", with an entry in it for each of "syms" (one not
  /// touched yet gets its declared state). "scope" must be in a body.
  SPP_EXP_FUN auto SnapshotSymbols(
    Vec<VariableSymbol*> const &syms,
    Scope const &scope)
    -> ScopeSnapshot;

  /// The whole state of the body "scope" is in, symbols and loans,
  /// for an edge to change and put back (an "exit", the scope ends
  /// a "ret" passes, a guard's edges): every symbol the walk has touched,
  /// whatever its scope and whether or not it is shadowed. "scope"
  /// must be in a body.
  SPP_EXP_FUN auto SnapshotFlow(
    Scope const &scope)
    -> ScopeSnapshot;

  /// Put every symbol in "snapshot", and its loans, back into
  /// their saved state.
  SPP_EXP_FUN auto RestoreSnapshot(
    ScopeSnapshot const &snapshot)
    -> void;
}
