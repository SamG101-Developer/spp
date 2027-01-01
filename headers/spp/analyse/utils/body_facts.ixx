module;
#include <spp/macros.hpp>

export module spp.analyse.utils.body_facts;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.destructure_utils;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.type_join;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::utils::body_facts, struct AssignmentDrops);
use(spp::analyse::utils::body_facts, struct BlockDrops);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::utils::body_facts, struct BranchDrops);
use(spp::analyse::utils::body_facts, struct CaseDrops);
use(spp::analyse::utils::body_facts, struct IndirectCall);
use(spp::analyse::utils::body_facts, struct JumpDrops);
use(spp::analyse::utils::body_facts, struct LogicalDrops);
use(spp::analyse::utils::body_facts, struct LoopDrops);
use(spp::analyse::utils::body_facts, struct LoweredNode);
use(spp::analyse::utils::body_facts, class NodeSet);
use(spp::analyse::utils::body_facts, struct WholePack);
use(spp::analyse::utils::body_facts, struct ResolvedCall);
use(spp::analyse::utils::body_facts, struct ResolvedCase);
use(spp::analyse::utils::body_facts, struct ResolvedClosure);
use(spp::analyse::utils::body_facts, struct StaticAccessUse);
use(spp::analyse::utils::pattern_solver, struct MatchPlan);

/// What analysis and the memory check work out about the nodes of a body, kept
/// beside the body rather than on its nodes. A fact is found by the node's
/// "NodeId", so a clone standing for a node ("AstClone") has its facts, and a
/// second occurrence ("AstDuplicate") none.
namespace spp::analyse::utils::body_facts {
  /// One kind of fact, by node.
  SPP_EXP_CLS template <typename T>
  class FactTable {
    /// Each held on its own, as one is read while others are recorded.
    Map<asts::NodeId, Unique<T>> _Facts;

  public:
    /// Record "node"'s, replacing any it has: a loop's body is
    /// checked twice, and the last check is the one that holds.
    auto Set(asts::Ast const &node, T fact) -> T& {
      auto &slot = _Facts[node.GetNodeId()];
      if (slot == nullptr) { slot = MakeUnique<T>(std::move(fact)); }
      else { *slot = std::move(fact); }
      return *slot;
    }

    /// The fact recorded for "node", if any.
    SPP_ATTR_NODISCARD auto Find(asts::Ast const &node) const -> Opt<T const&> {
      const auto it = _Facts.find(node.GetNodeId());
      return it != _Facts.end() ? Opt<T const&>(*it->second) : Nullopt;
    }

    /// The fact recorded for "node". Without one, "node" was not
    /// checked in this body: an internal error.
    SPP_ATTR_NODISCARD auto Of(asts::Ast const &node) const -> T const& {
      const auto fact = Find(node);
      if (not fact.has_value()) { spp::Ice(node, "no fact was recorded for this in its body"); }
      return *fact;
    }

    /// The fact of "node", made if there is none, for what is added to by its
    /// parent and by itself.
    SPP_ATTR_NODISCARD auto At(asts::Ast const &node) -> T& {
      auto &slot = _Facts[node.GetNodeId()];
      if (slot == nullptr) { slot = MakeUnique<T>(); }
      return *slot;
    }

    /// "Of", for what is around "node" to add to: where paths
    /// join, a path's drops are found after its node's check.
    SPP_ATTR_NODISCARD auto Edit(asts::Ast const &node) -> T& {
      return const_cast<T&>(Of(node));
    }
  };
}

/// The nodes something is true of.
SPP_EXP_CLS class spp::analyse::utils::body_facts::NodeSet {
  Set<asts::NodeId> _Nodes;

public:
  auto Mark(asts::Ast const &node) -> void;

  SPP_ATTR_NODISCARD auto Has(asts::Ast const &node) const -> bool;
};

/// What an assignment drops: for each target, the value it held
/// before the store, or none where nothing owned is overwritten.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::AssignmentDrops {
  Vec<Opt<drop_utils::OwnedValue>> Overwrite;
};

/// What a block drops. "Statements" and "Discarded" are per member:
/// the hidden temporaries that end with it, and whether its value is
/// a temporary going nowhere, dropped once made.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::BlockDrops {
  Vec<drop_utils::OwnedValue> End;
  Vec<Vec<drop_utils::OwnedValue>> Statements;
  Vec<bool> Discarded;
};

/// What a "case" branch drops on each way out: its end, its patterns
/// not matching, and its guard answering false (its patterns having
/// bound).
SPP_EXP_CLS struct spp::analyse::utils::body_facts::BranchDrops {
  Vec<drop_utils::OwnedValue> End, BadMatch, BadGuard;

  /// The "case" is over a temporary this branch does not take: it is
  /// dropped at the branch's end, or where the branch is left early
  /// ("CaseExpressionBranchAst::Target").
  bool KeepsTemporary = false;
};

/// What a "case" drops where it falls through every branch.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::CaseDrops {
  Vec<drop_utils::OwnedValue> FallThrough;

  /// It is over a temporary, which falling through keeps.
  bool KeepsTemporary = false;
};

/// What an "exit" or a "skip" drops: what each scope it leaves still
/// owns, innermost first, then what the join it jumps to ends.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::JumpDrops {
  drop_utils::OwnedScopes Owned;
  Vec<drop_utils::OwnedValue> AfterJump;
};

/// What an "and" or "or" drops on the path its right operand did not
/// run on, and on the one it did, with the temporaries it made.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::LogicalDrops {
  Vec<drop_utils::OwnedValue> ShortCircuit, AfterRhs, RhsTemporaries;

  /// The right operand's temporaries a condition holds on where it
  /// answers true: "RhsTemporaries" are dropped only where it answers
  /// false.
  Vec<scopes::VariableSymbol*> HeldWhenTrue;
};

/// What a loop drops on each way to its condition, from above or from
/// the end of its body (a "skip" holds its own); the condition's
/// temporaries, at the end of an iteration; and what the condition
/// still holds where it ends the loop.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::LoopDrops {
  Vec<drop_utils::OwnedValue> Entry, BackEdge, CondTemporaries, BadCond;
};

/// How a call holds a value called through its function type (a
/// closure, a "FunXxx" held in a variable): a "FunRef" borrowed, a
/// "FunMut" borrowed mutably, a "FunMov" taken.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::IndirectCall {
  asts::ConventionTag Conv;

  /// The value's own type, without its borrow, which lays out its
  /// "{ fn_ptr, env_ptr }"; and the function type it superimposes,
  /// whose "Out" is what the value returns.
  TypeRef Callee, FnSup;
  bool Borrowed;
};

/// What analysis decided about a call. A fold, and a call spreading an
/// open tuple, choose no overload themselves (their calls do), so they
/// have no "Proto".
SPP_EXP_CLS struct spp::analyse::utils::body_facts::ResolvedCall {
  /// The arguments the call passes: a copy of those written, analysed, spreads
  /// expanded, the receiver first, and then one keyword argument per parameter
  /// of the overload chosen ("ElaborateCall").
  Shared<asts::FunctionCallArgumentGroupAst> Passed = nullptr;

  /// The order "Passed", which is in parameter order, is evaluated in: as
  /// written, then the defaults. Positions in it; empty where no overload took
  /// the arguments (a fold, a call per pack length), so they are as written.
  Vec<std::size_t> RunOrder = {};

  /// The overload chosen, and the scope it is in.
  Scope const *FnScope = nullptr;
  FunctionPrototypeAst *Proto = nullptr;

  /// What "Self" stands for at this call, decided with the overload
  /// ("PassedOverload::SelfId").
  scopes::TypeId SelfId = nullptr;

  /// "PassedOverload::HasReceiver".
  bool HasReceiver = false;

  /// What a functor's method returns, where the constraint it is called
  /// through promises a wider type, which is then the call's ("Type"):
  /// "F: FunRef[(T,), Opt[U]]" given one returning "Some[U]".
  TypeRef Returned;

  /// Set for a value called through its function type.
  Opt<IndirectCall> Indirect = Nullopt;

  /// For a call through a "dyn" type, the vtable slot of the method
  /// called ("dyn_dispatch::SlotIndexOf"); none for any other call.
  Opt<std::size_t> DynSlot = Nullopt;

  /// Whether a "GenOnce" called is resumed where it is called, and if
  /// so whether what it yields is a borrow, which may point into its
  /// frame ("CompilerMetaData::FrameHome").
  bool AutoResumes = false;
  bool YieldsBorrow = false;

  /// Whether this is the call a resumed one makes its frame with: not
  /// resumed, its value the "GenOnce" ("$once").
  bool MakesFrame = false;

  /// The call's type, where no overload's return type gives it:
  /// - a fold whose callee returns "Void" is "Void", not a tuple of
  ///   them, and can stand as a statement ("drop(xs)..");
  /// - a fold over an open pack is the open tuple of a hidden result
  ///   pack ("packs::DeclareHiddenPack"), as long as the pack;
  /// - a call spreading an open tuple has the type its calls agree on
  ///   ("PerLength").
  Shared<TypeAst> Type = nullptr;

  /// A call spreading an open tuple ("f(..b)" in a template, "b" a variadic
  /// parameter) is not resolved itself: one call per pack length is, each with
  /// that many of the pack's elements ("b.0", ...), and one more with the
  /// pack's remainder still open, which only a variadic parameter takes. Every
  /// one must resolve, to one return type, which is this call's. Each
  /// instance, where the pack is a tuple, resolves the call as written.
  Vec<Shared<asts::PostfixExpressionOperatorFunctionCallAst>> PerLength = {};

  /// The return type as last spelled, and the scope it was spelled in,
  /// kept so it is built once there.
  Shared<TypeAst> Spelled = nullptr;
  Scope const *SpelledIn = nullptr;
};

/// How a "::" access is used, and what it is written on.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::StaticAccessUse {
  /// It is what a call calls ("A::f(..)").
  bool IsCallee = false;

  /// Its call can infer a generic class named without its arguments
  /// ("Vec::from(..)"), as only the call has the arguments. Not a fold's
  /// ("A::f(xs)..", where each element is a call), nor once nothing was
  /// inferred.
  bool MayLeaveReceiver = false;

  /// It is written on "Self" ("Self::f"), which each class reads as its own, so
  /// an abstract method named through it is the override.
  bool IsOnSelf = false;
};

/// What analysis decided about a "case".
SPP_EXP_CLS struct spp::analyse::utils::body_facts::ResolvedCase {
  /// The subject the branches match, analysed: a copy of the
  /// condition, or the name of "SubjectLet".
  Shared<asts::ExpressionAst> Subject = nullptr;

  /// A subject that is no place, held by a hidden "$case" let in the
  /// "case"'s scope when a destructuring pattern takes it apart: each
  /// pattern then clones a name, not the analysed expression, which
  /// would be analysed and checked a second time. A temporary of the
  /// condition's, so it is dropped where the subject was.
  Shared<asts::LetStatementInitializedAst> SubjectLet = nullptr;

  /// What the branches match, and do with the subject. Null while the
  /// branches are being analysed.
  Shared<MatchPlan> Plan = nullptr;

  /// The type the branches agreed on ("case_utils::JoinBranches"), so
  /// neither inference nor codegen joins them again. No type for a
  /// discarded "case", which joins nothing.
  type_join::AgreedType Agreed = {};
};

/// What analysis decided about a closure.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::ResolvedClosure {
  /// What it returns, written or agreed on by its "ret"s.
  Shared<TypeAst> RetType = nullptr;

  /// Its own type, minted once "RetType" is known.
  Shared<TypeAst> Type = nullptr;
};

/// A template's open pack, or a value of an open tuple, that a lowering uses
/// whole: a fold (".. + xs", "f(xs)..") is checked on its first elements, and
/// takes every one.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::WholePack {
  Shared<asts::IdentifierAst> Name;

  /// Whether its elements are only borrowed; and if not, whether they are
  /// moved: each is neither copied nor itself a borrow.
  bool Borrows = false;
  bool Moves = false;
};

/// What a node written as another was lowered to in analysis.
SPP_EXP_CLS struct spp::analyse::utils::body_facts::LoweredNode {
  /// The other node, analysed ("a.index_ref(i)" for "a[i]"). Null for one
  /// that only has "let"s run before it: a destructuring "case" pattern,
  /// which is its "let" alone, and the first element of a spread that is no
  /// place ("..g()"), which are read off one ("ExpandTupleSpread").
  Shared<asts::ExpressionAst> Node;

  /// The hidden "let"s run before it, in order: each holds an operand it
  /// reads more than once, or that runs first, or that has to outlive it
  /// ("$is"). They are where the node stands, not in a block of its own.
  Vec<Shared<asts::LetStatementInitializedAst>> First = {};

  /// The open packs it uses more of than "Node" names.
  Vec<WholePack> Whole = {};
};

/// The facts of one body: a function's (each instantiation has its
/// own), closures in it included. Reached through
/// "CompilerMetaData::Facts".
SPP_EXP_CLS struct spp::analyse::utils::body_facts::BodyFacts {
  /// What the function's own scope still owns at the body's end, and
  /// what a coroutine's frame owns before the body has run (the
  /// parameters taken by value), dropped if it is never resumed.
  Vec<drop_utils::OwnedValue> End;
  drop_utils::OwnedScopes OwnedAtStart;

  FactTable<AssignmentDrops> Assignments;
  FactTable<BlockDrops> Blocks;
  FactTable<BranchDrops> Branches;
  FactTable<ResolvedCall> Calls;
  FactTable<CaseDrops> Cases;
  FactTable<JumpDrops> Jumps;
  FactTable<LogicalDrops> Logicals;
  FactTable<LoopDrops> Loops;
  FactTable<ResolvedCase> Matches;
  FactTable<ResolvedClosure> Closures;

  FactTable<StaticAccessUse> StaticUses;

  /// The type a loop's "exit"s and its "else" agreed on
  /// ("type_join::TypeJoin"): no type for a loop with no "exit".
  FactTable<type_join::AgreedType> Exits;

  /// The call an "async" makes, over its locals, analysed to type its
  /// future. Read only in analysis, and kept as a scope opened under it (a
  /// generic argument's) points at its node.
  FactTable<Shared<asts::ExpressionAst>> AsyncCalls;

  /// The generator ("Gen[Yield, Send]") a "gen" is in, or a ".res"
  /// resumes.
  FactTable<scopes::TypeRef> Generators;

  /// What a node written as another was lowered to ("a[i]" to
  /// "a.index_ref(i)"): the later stages and type queries go to it, from
  /// the defaults on "Ast" and "TypeInferrableAst". Recorded by "Lower".
  FactTable<LoweredNode> Lowered;

  /// The written node a generated one was made from. A generated node reads
  /// off it what it does differently from a written one of its kind.
  FactTable<asts::Ast const*> MadeFrom;

  /// What an "is" binds where it matched (its pattern's names, and the
  /// subject narrowed by it), as views of the subject, for what it leads
  /// into to declare: an "and"'s right operand, a body
  /// ("expr_utils::BoundWhenTrue"). For a block a condition leads into (a
  /// loop's, a guard's, a boolean "case"'s), what that condition binds.
  FactTable<Vec<Shared<scopes::VariableSymbol>>> Bound;

  /// What a destructure expands to.
  FactTable<destructure_utils::ExpandedDestructure> Destructures;

  /// The subject an object pattern narrows, and it narrowed.
  FactTable<destructure_utils::NarrowedSubject> Narrowed;

  /// The type a "let"'s storage holds: the declared type, else the
  /// value's. Not the binding symbol's, which a narrowing "let" narrows
  /// while its storage holds the whole, wider subject.
  FactTable<scopes::TypeRef> Slots;

  /// What a member access names, "." or "::": none for a forwarded one,
  /// whose rewritten access has its own, nor for ".0".
  FactTable<member_lookup::ResolvedMember> Members;

  /// What a closure drops at its end.
  FactTable<Vec<drop_utils::OwnedValue>> Ends;

  /// What each scope out to the function's still owns where a "ret"
  /// leaves them, or where a coroutine may be destroyed at a "gen":
  /// innermost first.
  FactTable<drop_utils::OwnedScopes> Leaving;

  /// A field read off a temporary ("mk().a") drops the rest of it as
  /// its statement ends: less these paths, moved out of it.
  FactTable<Vec<Vec<spp::utils::InternedId>>> ReceiverRests;

  /// The arguments borrowing a temporary ("f(&mk())"): nothing holds
  /// it past the call, so its statement drops it.
  NodeSet BorrowedTemporaries;

  /// The parts moved into a value that a later part of it may leave
  /// unmade ("f(mk(), o?)"), by type: held for that edge to drop.
  FactTable<TypeRef> HeldParts;

  /// The field reads that are no end of a chain ("mk().a" in
  /// "mk().a.b"), and those whose value is only borrowed or discarded,
  /// so nothing is moved out of what they are read off.
  NodeSet ReadOnwards, ReadByBorrow;

  /// The logical operators whose true edge leads into a body
  /// ("LogicalExpressionAst::MarkCondition").
  NodeSet Conditions;

  /// The statements whose value nothing takes ("expr_utils::MarkValueDiscarded").
  /// A "case"'s branches then need not agree on a type, each one's value being
  /// discarded; a loop's "exit"s give none; and a block's final member is not
  /// moved out at its end.
  NodeSet Discarded;

  /// The calls made "async": what they borrow is held for as long as the future
  /// lives.
  NodeSet Spawned;

  /// The calls made to forward a receiver through its "FwdRef"/"FwdMut" sup
  /// ("marker_sups::BuildFwdCall"): each projects the receiver, and is no use
  /// of it. The method called on what it yields judges the borrow
  /// ("borrows::RefuseReplacingCallLoans").
  NodeSet Forwarding;

  /// The last call of "ResolvedCall::PerLength", whose open remainder must
  /// reach a variadic parameter rather than being split per length again.
  NodeSet OpenRemainders;

  /// Record that "node" is lowered to "lowered", whose node is made from it.
  /// Before "lowered" is analysed, which may ask.
  auto Lower(asts::Ast const &node, LoweredNode lowered) -> void;

  /// The node "made" was made from; none for a written one.
  SPP_ATTR_NODISCARD auto SourceOf(asts::Ast const &made) const -> Opt<asts::Ast const&>;
};
