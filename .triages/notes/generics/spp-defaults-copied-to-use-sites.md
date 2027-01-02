---
name: spp-defaults-copied-to-use-sites
description: "Parameter/attribute defaults are copied into every use site - what they may hold, how a scoped one is run as a closure, when they are analysed"
updated: 2026-12-30
---

A parameter default is cloned into every call that leaves the argument out (`arg_naming::NameFnArgs`), and an
attribute default into every object initializer that leaves the attribute out
(`ObjectInitializerArgumentGroupAst`). Everything below follows from that (settled 2026-09-10).

**What a default may be:** any expression that cannot leave the code running it. A `ret`, `gen` or `?` directly in one is
E108 (`default_values::RequireNotInDefault`, through `CompilerMetaData::DefaultValueScope`); in a closure written there it
is fine, as `EnterFn` clears that field. Until 2026-12-24 anything opening a scope was refused too.

**A default that declares something is run as `(|| -> type { written })()`** (`default_values::AnalyseDefault`, the one place defaults
are analysed). Its names mean what they mean in the callee or class, so its scopes hang from there, but it is checked and
generated in the caller: walking up from them never reaches the caller's body, which holds the flow (`FlowOf`). A closure
is a body of its own. Whether one is needed is read off the analysis: the copy is analysed in a scope of its own
(`Scope::IsDefaultValue`), and wrapped if that then holds a scope or a `let` binding (a comparison chain's `$cmp` has no
scope). `ScopeManager::Enter` lets a caller into what is written in such a scope.

**Its target is the type of what it is the default of**, passed to `AnalyseDefault` by every caller, and never the target
of the call or object taking it: `[Some(val=1), None]` needs it, or is held to its first element's type (bug 147).

**A `cmp` generic in one has no global yet** when the caller is generated before the callee, so `IdentifierAst` uses the
bound value itself.

**When parameter defaults are checked:** in the function's own analysis, declared or an instance, or sooner when a call
could leave one out (`FunctionPrototypeAst::QueryDefaults`, a `DeclPart`; since M.5a, no queue). The call asks before it
judges its candidates, as a candidate's type mismatch is caught and listed as why it does not fit: asked later, a bad
default would be an error of the call. Never with the signature: a default can call the function itself.

**A default that takes itself is E145** (`AnalyseDefault`, `ScopeTree::RunningDefaults`): the same one being analysed
already, in the same scope with the same bindings, comes round every time. With others it can end: `Q[Q[M]]`'s
`k: U32 = T().m()` takes `Q[M]`'s, then `M`'s. Types that grow without end are E109 already.

**Generic callees** substitute from `DefaultVal`, which stays as written (`_Default` is the copy checked where it is
declared; an instance's `DefaultVal` is already in the instance's terms), and analyse the copy in the callee's scope by swapping `CurrentScope` on the existing manager, as
attribute defaults do - never a fresh `ScopeManager`.

**`cmp` generic defaults** are folded with `QueryCompTime` where the bound value is emitted (`CmpStatementAst::CodeGen`,
constant context), mirroring `StaticMemberAccessAst`. Not at binding time: that is analysis, before any `cmp` constant
has been folded. Related: [[spp-comp-generic-default-crash]], [[spp-self-type-resolution]].

**Open bug (found 2026-09-22): a non-generic default is re-resolved in the *caller's* scope.** `InferAllGns`
calls `InferType` on the cloned default at the call site, and `StaticMemberAccessAst` re-resolves its lhs from
`sm->CurrentScope` every time (no cached ns symbol). std's `sleep(.., clock: S32 = cffi::clock_realtime)` called from
outside std -> `ConvertPostfixToNestedScope("cffi")` is null -> segfault in `FindVarSymbol`. Passing the arg explicitly
avoids it. Any default naming something the caller cannot see (unimported type, module-relative path) has the same shape.
