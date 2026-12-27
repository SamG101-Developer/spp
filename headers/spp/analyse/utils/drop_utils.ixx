module;
#include <spp/macros.hpp>

export module spp.analyse.utils.drop_utils;
import spp.utils.interner;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::memory_state, struct Loan);
use(spp::analyse::utils::memory_state, struct MemoryState);
use(spp::analyse::utils::memory_state, struct ScopeSnapshot);
use(spp::analyse::utils::regions, struct PlaceStep);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionOperatorRuntimeMemberAccessAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::analyse::utils::drop_utils {
  /// A value owned where its lifetime ends, so that LLVM codegen can inject a
  /// drop there. Record the name on the symbol, the paths of the parts already
  /// moved from (ie for an overall partially moved symbol), and where the ast
  /// was declared at so shadowing isn't an issue. The "TakenApart" list is the
  /// list of "containers" that have been destructures into parts; "drop" is not
  /// injected for them.
  SPP_EXP_CLS struct OwnedValue {
    Shared<IdentifierAst> Name;
    Vec<Vec<spp::utils::InternedId>> Moved;
    Opt<std::size_t> DeclaredAt;
    Vec<Vec<spp::utils::InternedId>> TakenApart;
  };

  /// Add "drops" to a construct's drops at one of its edges ("into", one
  /// of the lists in its facts: a join's, after the construct's own
  /// Stage 8 recorded its), newest first.
  SPP_EXP_FUN auto AddDrops(
    Vec<OwnedValue> &into, Vec<OwnedValue> drops) -> void;

  /// What a way out of several scopes drops: one entry per scope
  /// left, innermost first, each newest first ("OwnedIn").
  SPP_EXP_CLS using OwnedScopes = Vec<Vec<OwnedValue>>;

  /// What "state" (one path's state of "sym", declared in
  /// "owner_scope") still owns of it, for that path to drop: none
  /// for a value it does not hold, or holds on only some of the
  /// paths that met before it (they dropped it then). Its type's
  /// destructor is instantiated, and one missing a part its
  /// destructor needs is an error (E106).
  SPP_EXP_FUN auto OwnedOnPath(
    VariableSymbol const &sym, MemoryState const &state, Scope const &owner_scope,
    Ast const &at, ScopeManager &sm, CompilerMetaData &meta) -> Opt<OwnedValue>;

  /// The owners of the scopes around "scope" (from its parent out to
  /// the function's, "EnclosingFnScope"), each with the scope declaring
  /// it: what a join inside "scope" can find held on only some of its
  /// paths. "scope"'s own are left out: a "case"'s or loop's holds "is"
  /// bindings that exist only where they matched.
  SPP_EXP_FUN auto OwnersAround(
    Scope const &scope, CompilerMetaData const &meta) -> Map<VariableSymbol const*, Scope const*>;

  /// The part at "steps" taken out of a value of type "root" (by "move")
  /// leaves a hole in every value the path runs through, the root
  /// included: E106 if one of them has its own "drop", which could not
  /// run on what is left, unless it was taken apart ("taken_apart",
  /// field-name paths), so its "drop" does not run. The part the path
  /// ends on hands its own "drop" to whoever took it. "exit_point" is
  /// where the rest ends.
  SPP_EXP_FUN auto RaiseIfPathStrandsDestructor(
    TypeRef const &root, Vec<regions::PlaceStep> const &steps, Ast const &move,
    Ast const &exit_point, ScopeManager &sm, CompilerMetaData &meta,
    Vec<Vec<spp::utils::InternedId>> const &taken_apart = {}) -> void;

  /// Sort a path's drops newest first, by where each is declared.
  SPP_EXP_FUN auto SortNewestFirst(
    Vec<OwnedValue> &owned) -> void;


  /// The end of "scope" at "end": what its owners
  /// ("Scope::GetOwners") still hold there, newest first, for code
  /// generation to drop ("OwnedOnPath"). One held on only some of
  /// the paths that met is not listed: the paths still holding it
  /// dropped it before they met.
  SPP_EXP_FUN auto EndRegion(
    Scope const &scope, Ast const &end,
    ScopeManager &sm, CompilerMetaData &meta) -> Vec<OwnedValue>;

  /// The loans what "scope" owns hold end with it.
  SPP_EXP_FUN auto ReleaseOwnedLoans(
    Scope const &scope) -> void;

  /// One of the paths meeting at a join: its state ("nullptr" for
  /// the state now), what names it in an error, and where it ends,
  /// for what it drops there.
  SPP_EXP_CLS struct JoinPath {
    memory_state::ScopeSnapshot const *State;
    Ast *At;
    Ast const *End;
  };

  /// Where "paths" meet: each of "syms" takes their states joined,
  /// and a value of one of "owners" ("OwnersAround") held on only
  /// some of them is dropped at the end of each path still holding
  /// it, so after the join it is held on none. "carried", where
  /// given, is joined in first as the path whose state is carried
  /// on, and drops nothing. What each path drops, by its index,
  /// newest first.
  SPP_EXP_FUN auto JoinPaths(
    Vec<VariableSymbol*> const &syms, Vec<JoinPath> const &paths,
    Map<VariableSymbol const*, Scope const*> const &owners, ScopeManager &sm, CompilerMetaData &meta,
    Opt<JoinPath> const &carried = Nullopt) -> Vec<Vec<OwnedValue>>;

  /// "sym"'s state on "path": its snapshot's, or the state now for a
  /// path with none.
  SPP_EXP_FUN auto StateOnPath(
    JoinPath const &path, VariableSymbol const &sym, Scope const &scope) -> memory_state::MemoryState;

  /// The loans held where "paths" meet: "carried" (named by
  /// "carried_at"; else the first path's), joined with every path's,
  /// as "JoinPaths" joins states. A path with no state is the state now.
  SPP_EXP_FUN auto JoinedPathLoans(
    Vec<JoinPath> const &paths, Scope const &scope, Opt<Vec<memory_state::Loan> const&> carried = Nullopt,
    Opt<Ast&> carried_at = Nullopt) -> Vec<memory_state::Loan>;

  /// A value nothing after the join names ("sym", owned by
  /// "owner_scope"), dropped at the end of every path still holding
  /// it, whatever the others hold: added to "drops", by path.
  SPP_EXP_FUN auto DropOnEveryPath(
    VariableSymbol const &sym, Scope const &owner_scope, Vec<JoinPath> const &paths,
    Vec<Vec<OwnedValue>> &drops, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A stretch of code whose hidden temporaries (the "$" lets a
  /// lowering makes: "$is", "$cmp", "$fold", ...) end together at
  /// its end: a statement, a logical operator's right operand, a
  /// loop's condition and body. Nothing can name one after it, so
  /// what each still owns is dropped there. Opened on the scope the
  /// stretch declares them in, before it is checked.
  SPP_EXP_CLS struct TemporaryRegion {
    explicit TemporaryRegion(Scope const &scope);

    /// Every temporary "scope" has declared (a loop's, whose
    /// iteration a "skip" ends).
    static auto Whole(Scope const &scope) -> TemporaryRegion;

    /// The temporaries declared in it so far, oldest first.
    SPP_ATTR_NODISCARD auto Declared() const -> Vec<VariableSymbol*>;

    /// End them at "end": what they still own, newest first, for
    /// code generation to drop there, after which they are gone. A
    /// statement that is itself a temporary's "let" ("own_let", a
    /// lowering's "let $x = .." read by the statements after it)
    /// does not end that one.
    auto End(
      Ast const &end, ScopeManager &sm, CompilerMetaData &meta,
      Opt<IdentifierAst const&> own_let = Nullopt) const -> Vec<OwnedValue>;

    /// What they still own, without ending them: for a way out of
    /// the stretch part way through (a loop's condition ending it).
    /// Those in "except" are passed over: held only where a
    /// condition is true ("LogicalExpressionAst::HeldWhenTrue"), they
    /// are not held on its false edge.
    SPP_ATTR_NODISCARD auto Held(
      Ast const &end, ScopeManager &sm, CompilerMetaData &meta,
      Vec<VariableSymbol*> const &except = {}) const -> Vec<OwnedValue>;

  private:
    Scope const *_Scope;
    std::size_t _From;
  };

  /// A loop's iteration starts afresh for the bindings its own
  /// scope declares (its condition's "is" bindings): their states
  /// from an earlier iteration are forgotten, so each reads as on
  /// the first.
  SPP_EXP_FUN auto ForgetIterationBindings(
    Scope const &loop_scope) -> void;

  /// Leaving the function early at "exit_point" (a "ret" or "?"):
  /// every scope out to the function's ends there ("EndRegion"), on
  /// a copy of the state, which the walk goes on past. What each
  /// still owns, innermost first.
  SPP_EXP_FUN auto OwnedUpToFn(
    Ast const &exit_point,
    ScopeManager &sm, CompilerMetaData &meta) -> OwnedScopes;

  /// "OwnedUpToFn" for an "exit" out of "num_exits" loops: every
  /// scope out to the last loop left ends there. With a "skip"
  /// after the "exit"s ("has_skip"), the loop it continues stays,
  /// but its iteration ends: what an "is" in its condition bound
  /// is dropped, into "iteration".
  SPP_EXP_FUN auto OwnedUpToLoop(
    Ast const &exit_point, std::size_t num_exits,
    bool has_skip, ScopeManager &sm, CompilerMetaData &meta,
    Vec<OwnedValue> &iteration) -> OwnedScopes;

  /// What a coroutine abandoned at "suspend_point" (a "gen") still
  /// owns there, for its frame's destruction to drop: each scope
  /// from the current one out to the coroutine's own. Every borrow
  /// has ended there.
  SPP_EXP_FUN auto OwnedAtSuspend(
    Ast const &suspend_point, ScopeManager &sm,
    CompilerMetaData &meta) -> OwnedScopes;

  /// Before writing into "target", check if the part being written into is
  /// considered "owned" or not. This might be assigning into a field, or maybe
  /// the value under a borrow. If owned, the value there needs to be dropped
  /// first. Return the owned value if it exists, otherwise Nullopt.
  SPP_EXP_FUN auto OwnedBeforeWrite(
    Opt<VariableSymbol const&> sym, ExpressionAst &target, ScopeManager &sm,
    CompilerMetaData &meta) -> Opt<OwnedValue>;

  /// Find the "drop" method superimposed over the type via
  /// the "std::ops::drop::Drop" type (either directly or via
  /// a base class being extended). Nullptr for when a drop
  /// method isn't provided (std::mem::ops::drop fallback).
  SPP_EXP_FUN auto FindDropOverload(
    TypeSymbol const &type_sym, ScopeManager &sm,
    CompilerMetaData &meta) -> FunctionPrototypeAst*;

  /// Whether the call to "proto" ends the value "arg" gives it,
  /// so nothing can use it, or what it borrows, afterwards:
  /// "std::mem::ops::drop", or the receiver ("is_receiver") of the
  /// value's own "Drop::drop".
  SPP_EXP_FUN auto EndsArgument(
    FunctionPrototypeAst const &proto, FunctionCallArgumentAst const &arg, bool is_receiver,
    ScopeManager &sm, CompilerMetaData &meta) -> bool;

  /// Whether a type needs dropping or not - if is has a drop
  /// method of its own, or contains a fields that does. Some
  /// primitive type wrappers - integers, bools, structs of
  /// them - destroy to nothing, so have no drop code. Borrows
  /// are not dropped through either, only owned values.
  SPP_EXP_FUN auto NeedsDrop(
    TypeRef const &type, ScopeManager &sm,
    CompilerMetaData &meta) -> bool;

  /// When a value is being dropped, ensure that the drop
  /// method and all of its fields' drop methods are available
  /// (have been generated). The standard tree walk may have not
  /// reached it yet when needed. Banning recursive types in
  /// semantic analysis means we will never get a cycle here
  /// either.
  /// The places in "taken_apart" (paths of field names, the empty
  /// path the value itself: "OwnedValue::TakenApart") are destroyed
  /// field by field without their type's own "drop", so it is their
  /// parts' destructors that have to exist.
  /// "at" is the drop point asking for it, shown with an error in a
  /// destructor's body ("Instantiated here").
  SPP_EXP_FUN auto EnsureDropInstantiated(
    TypeRef const &type, ScopeManager &sm, CompilerMetaData &meta,
    Vec<Vec<spp::utils::InternedId>> const &taken_apart = {},
    Opt<Ast const&> at = Nullopt) -> void;

  /// The field read ending "expr" when "expr" is a chain of field reads
  /// that starts at a temporary ("mk().a", "mk().a.b"), or none. The
  /// temporary owns what the chain reads: the first read makes it and
  /// drops what is left of it as the statement ends ("BodyFacts::ReceiverRests"),
  /// so a value only borrowed or discarded there is no temporary of its
  /// own ("ReadByBorrow").
  SPP_EXP_FUN auto FieldReadOffTemporary(
    ExpressionAst &expr, ScopeManager &sm, CompilerMetaData &meta)
    -> asts::PostfixExpressionOperatorRuntimeMemberAccessAst*;

  /// The type of the temporary "expr" makes, if it makes one: a value that names no place
  /// ("mk()", "Str::from(..)", "(a, b)"), owned rather than borrowed,
  /// and not "Copy". Nothing holds it past the full expression making
  /// it, so one that expression does not move on is dropped as its
  /// statement ends.
  SPP_EXP_FUN auto TemporaryType(
    ExpressionAst &expr, ScopeManager &sm,
    CompilerMetaData &meta) -> Opt<TypeRef>;

  /// Whether "expr" makes a temporary ("TemporaryType") that is dropped here
  /// or later: its "drop" is instantiated.
  SPP_EXP_FUN auto IsTemporary(
    ExpressionAst &expr, ScopeManager &sm,
    CompilerMetaData &meta) -> bool;
}
