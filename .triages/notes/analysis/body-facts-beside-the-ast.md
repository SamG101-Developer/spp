---
name: body-facts-beside-the-ast
description: "What analysis works out about a node goes in its body's BodyFacts, by NodeId, not on the node; AstClone keeps the id, AstDuplicate makes a new node"
updated: 2026-12-29
---

`BodyFacts` (`analyse/utils/body_facts.ixx`) holds what a stage works out about the nodes of one body, a `FactTable` per
kind of fact. A `FunctionPrototypeAst` owns its body's (`_Facts`); an instantiation has its own prototype, so its own
facts. Stages reach it through `meta.Facts`. All that the memory check decides is there (phase C): what each construct drops,
and the marks (`NodeSet`) one node's check puts on another (`ReadByBorrow`, `BorrowedTemporaries`, `Conditions`).

- **Set in** the prototype's types (its parameters only), analysis, memory check (`_CheckBodyMemory`) and code generation. A closure uses its function's. A `cmp`'s
  value and an attribute's default are checked with throwaway facts: neither is generated from the node checked.
- **By `NodeId`, not address:** throwaway nodes are freed during analysis, and a new one at the same address would find
  the old one's facts. The counter is never reset, as some nodes (the common types) outlive a compile.
- **`AstClone` keeps the id:** the copy stands for its original, so finds its facts. **`AstDuplicate`** gives new ids at
  every depth: a second occurrence, analysed for itself. A default taken by a call or initializer uses it, and
  the copy an `async` types its call by. Analysing two clones that share an id overwrites the first's facts, and frees
  what they held: a call's arguments (`ResolvedCall::Passed`), which scopes point into.
- **A missing fact is an ICE** ("no fact was recorded for this in its body"): the node was generated in a body it was not
  checked in, or was never checked.
- **A second `Set` replaces:** a loop's body is checked twice. `Edit` adds to a fact already set: a join gives each path
  its drops after the path's own check. A mark is only ever added, and an unmarked node reads as "no", with no ICE.
- **The prototype has its facts from the start**, and `meta.Facts` is never null: its parameters are analysed before its body (`QueryTypes`).
- **An instance's parameters have none:** they are copied from the template, not analysed again, and the template's
  facts are in its own terms (`T`). A pattern in one would need some, so it moves into the body ([[param-patterns-are-lets]]).
- **A node written as another** (`a[i]` as `a.index_ref(i)`) records what it was lowered to in `Lowered`, in analysis,
  with the hidden `let`s run before it (`LoweredNode::First`) and the open packs it uses whole (`Whole`, for a fold),
  and overrides none of the later stages or type queries: the defaults on `Ast`, `TypeInferrableAst` and
  `PostfixExpressionOperatorAst` (`WalksOperand`, `OnceFrame`) go to it. `InferTypeRef` is no longer pure for this, so
  a new expression that forgets it compiles, and is an ICE when asked its type.
  One that needs its own part of a stage overrides that stage alone (`.res` its type, `~` its type before analysis) and
  calls the default for the rest. A clone keeps its node's id, so an operand as written finds its lowered copy's facts.
- **Record a lowering with `BodyFacts::Lower`**, before analysing the node it makes. It also records on that node what it
  was made from (`SourceOf`), which a generated node reads to differ from a written one: an iterable loop's iterator
  ends with its loop, an `is`'s `case` keeps its bindings. A node deeper in a lowering sets `MadeFrom` itself (the
  closure of an `async`). No flag on the generated node.
- **A spread that is no place** (`f(..g())`, `(..g(), 1)`) gives its first element a `let` to run first, with no node,
  so it runs where it is written. An empty tuple has no element, so its argument group or tuple literal runs it, before
  everything. The `let` declares its name in codegen too: run it before asking the element's type (`LlvmAddrOf`).
  A tuple literal expands its spreads in place: memory checks and comp keys read its elements after
  analysis, some with no facts to look a lowering up in.
- **A `case` pattern** is lowered to its `let` with no node (`LoweredNode::Node` null), or for `== x` to the comparison.
  A destructure is not in `Lowered`: the later stages work between and after its `let`s, so it has `Destructures`.
- **A node made at codegen** has no fact unless it is given one (`fn_impls::YieldWith`).

**Why:** a fact on the node has to be copied by hand in `Clone()`, and which ones are has drifted
([[ast-clone-carries-cached-analysis]]). The plan is `ast-analysis-separation` (local, phases C on move the rest).

**How to apply:** a new result is a struct and a table in `body_facts.ixx`, not a member. A
reference from `Set` or `Of` outlives other nodes' `Set`s, as each fact is held on its own, so a fact can be filled in
while nested nodes are analysed (`Destructures`). A second `Set` for the same node overwrites it in place.
`.tools/ast-state.txt` fails a commit that adds a member to a node instead.
