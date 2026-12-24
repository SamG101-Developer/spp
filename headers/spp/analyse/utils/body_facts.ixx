module;
#include <spp/macros.hpp>

export module spp.analyse.utils.body_facts;
import spp.analyse.utils.drop_utils;
import spp.asts.ast;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.types;
import std;

use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::body_facts, struct AssignmentDrops);
use(spp::analyse::utils::body_facts, struct BlockDrops);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::utils::body_facts, struct BranchDrops);
use(spp::analyse::utils::body_facts, struct CaseDrops);
use(spp::analyse::utils::body_facts, struct JumpDrops);
use(spp::analyse::utils::body_facts, struct LogicalDrops);
use(spp::analyse::utils::body_facts, struct LoopDrops);

/// What analysis works out about the nodes of a body, kept beside
/// the body rather than on its nodes. A fact is found by the
/// node's "NodeId", so a clone standing for a node ("AstClone")
/// has its facts, and a second occurrence ("AstDuplicate") none.
namespace spp::analyse::utils::body_facts {
  /// One kind of fact, by node.
  SPP_EXP_CLS template <typename T>
  class FactTable {
    Map<asts::NodeId, T> _Facts;

  public:
    /// Record "node"'s, replacing any it has: a loop's body is
    /// checked twice, and the last check is the one that holds.
    auto Set(asts::Ast const &node, T fact) -> void {
      _Facts.insert_or_assign(node.GetNodeId(), std::move(fact));
    }

    /// The fact recorded for "node", if any.
    SPP_ATTR_NODISCARD auto Find(asts::Ast const &node) const -> Opt<T const&> {
      const auto it = _Facts.find(node.GetNodeId());
      return it != _Facts.end() ? Opt<T const&>(it->second) : Nullopt;
    }

    /// The fact recorded for "node". Without one, "node" was not
    /// checked in this body: an internal error.
    SPP_ATTR_NODISCARD auto Of(asts::Ast const &node) const -> T const& {
      const auto fact = Find(node);
      if (not fact.has_value()) { spp::Ice(node, "no fact was recorded for this in its body"); }
      return *fact;
    }

    /// "Of", for what is around "node" to add to: where paths
    /// join, a path's drops are found after its node's check.
    SPP_ATTR_NODISCARD auto Edit(asts::Ast const &node) -> T& {
      return const_cast<T&>(Of(node));
    }
  };

  /// The nodes something is true of.
  SPP_EXP_CLS class NodeSet {
    Set<asts::NodeId> _Nodes;

  public:
    auto Mark(asts::Ast const &node) -> void { _Nodes.insert(node.GetNodeId()); }

    SPP_ATTR_NODISCARD auto Has(asts::Ast const &node) const -> bool { return _Nodes.contains(node.GetNodeId()); }
  };
}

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
  /// ("meta->LlvmCaseTemporary").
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
  FactTable<CaseDrops> Cases;
  FactTable<JumpDrops> Jumps;
  FactTable<LogicalDrops> Logicals;
  FactTable<LoopDrops> Loops;

  /// What a closure drops at its end, and a fold after its calls.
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

  /// The field reads that are no end of a chain ("mk().a" in
  /// "mk().a.b"), and those whose value is only borrowed or discarded,
  /// so nothing is moved out of what they are read off.
  NodeSet ReadOnwards, ReadByBorrow;

  /// The logical operators whose true edge leads into a body
  /// ("LogicalExpressionAst::MarkCondition").
  NodeSet Conditions;
};
