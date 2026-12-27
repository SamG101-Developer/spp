module;
#include <spp/macros.hpp>

export module spp.analyse.utils.memory_state;
import spp.analyse.utils.regions;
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

namespace spp::analyse::utils::memory_state {
  /// Where paths that met disagreed about one aspect of a symbol, containing
  /// the path whose state was carried on, and one that differed from it. An
  /// error about the disagreement names both. Covers issues for "maybe init",
  /// "maybe moved", etc.
  SPP_EXP_CLS struct PathsDisagree {
    Ast *First = nullptr;
    Ast *Other = nullptr;
  };

  /// A part moved off a symbol on some of the paths that met, and not on
  /// others. Stores the part (as a place), and the path disagreement info.
  SPP_EXP_CLS struct MaybeMovedPart {
    regions::PlaceAt Part;
    PathsDisagree Paths;
  };

  /// What was done to a loan's root (or a place overlapping it)
  /// while the loan was held, which is an error only if the
  /// holder is used again: the root moved or written over, or
  /// borrowed or read where the loan allows neither. "Second"
  /// is the conflicting use.
  SPP_EXP_CLS struct LoanConflict {
    bool Moved = false;
    Ast const *First = nullptr;
    Ast const *Second = nullptr;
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
  };

  /// Every loan held in one function (or closure) body ("FlowState").
  SPP_EXP_CLS using LoanSet = Vec<Loan>;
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
  Ast const *AstInitialization = nullptr;

  /// The ast that moved this value (the site). Initialising the value clears
  /// it, so the moved and initialisation state are mutually exclusive.
  Ast const *AstMoved = nullptr;

  /// The value is held on some of the paths that met and not on others, such as
  /// being initialised on one, and moved or never given a value on another.
  Opt<PathsDisagree> MaybeInit;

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
  Ast const *AstLastInitialization = nullptr;

  /// Set the initialisation marker, reset the moved marker, clear the partial
  /// move list, and mark the value given.
  auto InitializedBy(Ast const &ast) -> void;

  /// Set the moved marker, reset the initialisation marker. A whole move also
  /// takes every part, so the partial moves go.
  auto MovedBy(Ast const &ast) -> void;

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
  LoanSet Loans;
};

/// One way a "skip" or an "exit" leaves a loop's body: the statement
/// (which the loop's join hands the drops of its edge), the token it
/// is at (where the edge is named), and memory there, taken with the
/// loans of the scopes it leaves released.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::LoopEdge {
  asts::LoopControlFlowStatementAst *Stmt = nullptr;
  Ast const *At = nullptr;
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
/// scope while Stage 8 walks the body; a path is a copy of it, and paths meet
/// by joining copies.
SPP_EXP_CLS struct spp::analyse::utils::memory_state::FlowState {
  StableMap<VariableSymbol const*, MemoryState> States;
  LoanSet Loans;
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
  static auto Of(Scope const &scope, VariableSymbol *binding, Ast const &into) -> HeldValue;

  /// What an assignment gives "target": the "whole" of it, which holds its old
  /// loans until then, or a part.
  static auto For(Scope const &scope, VariableSymbol const *target, bool whole, Ast const &into) -> HeldValue;

  /// What an "exit" gives its loop, whose value goes into "outer".
  static auto Inside(Scope const &scope, HeldValue const *outer, Ast const &at) -> HeldValue;

  /// What a "ret" returns: it may not hold a loan of the frame it leaves.
  static auto Leaving(Scope const &scope, Ast const &into) -> HeldValue;

  ~HeldValue();
  HeldValue(HeldValue const &) = delete;
  auto operator=(HeldValue const &) -> HeldValue& = delete;

  /// Hand what the value holds to "to", which takes it.
  auto PassTo(VariableSymbol &to) const -> void;

  /// What holds the value's loans, if anything can.
  VariableSymbol *Holder;

  /// Where the value goes, for errors.
  Ast const *Into;

  /// What it is given to in place of another value, whose loans end then.
  VariableSymbol const *Replaces = nullptr;

  /// Whether it leaves the function.
  bool Leaves = false;

private:
  HeldValue(
    Scope const &scope, VariableSymbol *holder, bool hidden, Ast const &into, VariableSymbol const *replaces,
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
/// is used whilst stage 8 does its walk.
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
    MemoryState &into, MemoryState const &other, Opt<Ast&> into_path,
    Opt<Ast&> other_path) -> void;

  /// The states of "sym" on the paths that meet, joined into the
  /// first ("Join"), each given with its path. A value fully taken
  /// apart on a path is consumed, so where another path moved it
  /// whole, the two agree: it is settled into a whole move first.
  /// Only then: paths that all took its parts keep them, so a part
  /// written back after the join is put back, not written into a
  /// moved value. "scope" is where the symbol's type resolves.
  SPP_EXP_FUN auto JoinAll(
    Vec<Pair<MemoryState, Ast*>> paths, VariableSymbol const &sym,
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
  /// the symbol's own. That is its state as declared: what Stage 2 (comp
  /// symbols) and Stage 7 (declarations) write, and what a module-level "cmp"
  /// statement's Stage 8 reads.
  SPP_EXP_FUN auto StateOf(
    Scope const &scope, VariableSymbol const &sym) -> MemoryState&;

  /// The state of "sym" in "snapshot", or its state as declared if the flow
  /// had not touched it.
  SPP_EXP_FUN auto StateIn(
    ScopeSnapshot const &snapshot, VariableSymbol const &sym) -> MemoryState;

  /// The loans held in the body "scope" is in.
  SPP_EXP_FUN auto LoansOf(
    Scope const &scope) -> LoanSet&;

  /// The loans "holder" holds.
  SPP_EXP_FUN auto LoansHeldBy(
    LoanSet const &loans, VariableSymbol const &holder) -> Vec<Loan const*>;

  /// End every loan "holder" holds, as it ends (its scope ends, it
  /// is given a new value, an "exit" leaves its scope).
  SPP_EXP_FUN auto ReleaseLoans(
    LoanSet &loans, VariableSymbol const &holder) -> void;

  /// End every loan "call" holds while its arguments are checked ("Loan::InCall").
  SPP_EXP_FUN auto ReleaseCallLoans(
    LoanSet &loans, Ast const &call) -> void;

  /// What holds "loan", for an error: its holder's name, or where a call's borrow was made.
  SPP_EXP_FUN auto HeldAt(
    Loan const &loan) -> Ast const*;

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

  /// Join "other", the loans held on the path "other_path", into
  /// "into", those on "into_path": a loan held on either is held,
  /// and one held on only one of them is a maybe naming both.
  SPP_EXP_FUN auto JoinLoans(
    LoanSet &into, LoanSet const &other, Opt<Ast&> into_path,
    Opt<Ast&> other_path) -> void;

  /// Whether two sets hold the same loans, maybes included.
  SPP_EXP_FUN auto SameLoans(
    LoanSet const &lhs, LoanSet const &rhs) -> bool;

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
