module;
#include <spp/macros.hpp>

export module spp.asts.meta.compiler_meta_data;
import spp.analyse.scopes.type_key;
import spp.codegen.llvm_coros;
import spp.utils.ptr;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::utils::memory_state, struct HeldValue);
use(spp::analyse::utils::type_join, class TypeJoin);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LoopExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, enum class CompilerStage);
use(spp::asts::meta, enum class FnKind);
use(spp::asts::meta, enum class SubjectOnMatch);
use(spp::asts::meta, struct CleanContextGuard);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::asts::meta, struct ExprContext);
use(spp::asts::meta, struct FnContext);
use(spp::asts::meta, struct CompTimeCallArgs);
use(spp::asts::meta, struct LlvmLoopInfo);
use(spp::asts::meta, struct MetaGuard);

SPP_EXP_CLS enum class spp::asts::meta::CompilerStage {
  kNone = 0,
  kGenTopLvlScopes, // stage 2
  kGenTopLvlAliases, // stage 3
  kResolveDeclarations, // stage 4
  kLoadSupScopes, // stage 5
  kAttachSupScopes, // the tail of stage 5
  kPreAnalyseSemantics, // stage 6
  kAnalyseSemantics, // stage 7
  kCheckMemory, // stage 8
  kMonomorphise, // between stages 8 and 10
  kPreCodeGen, // stage 10
  kCodeGen, // stage 11
};

/// What a "case" branch's match edge does with the subject, once
/// its patterns (and guard) have matched: take it (a pattern binds
/// by move off it), or keep it owned.
SPP_EXP_CLS enum class spp::asts::meta::SubjectOnMatch {
  kKeep,
  kTake,
};

/// The LLVM blocks belonging to a single enclosing loop,
/// tracked so that "exit" and "skip" loop flow control
/// statements can branch to the correct loop. The stack
/// of these is ordered outermost-first, so the innermost
/// loop is the back element.
SPP_EXP_CLS struct spp::asts::meta::LlvmLoopInfo {
  /// The LLVM building block for the condition.
  llvm::BasicBlock *CondBB = nullptr;

  /// The LLVM building block for the end section; the part
  /// after the loop.
  llvm::BasicBlock *EndBB = nullptr;

  /// The LLVM phi node to receive values into from the loop
  /// exiting with a value.
  llvm::PHINode *Phi = nullptr;

  /// The loop's own scope, where its condition is evaluated. An
  /// "exit" or a "skip" leaves every scope inside it without
  /// reaching their ends, so what they deferred runs at the
  /// jump ("EmitScopeExit"); an "exit" leaves this one too.
  Scope const *LoopScope = nullptr;

  /// The loop's own type, which each value reaching the phi node
  /// is coerced into; null when the loop yields no value.
  Shared<TypeRef> Type = nullptr;

  /// How many temporaries were held as the loop began: an "exit" or
  /// "skip" drops those after it.
  std::size_t TemporaryDepth = 0;
};

/// What a "cmp" call binds for its callee when evaluated: its
/// parameters' values and its generic arguments. The call sets
/// them and runs the callee's body, which reads them, and writes
/// each parameter's final value back for a "&mut" argument. A
/// guard starts with none (the call's own guard included), so a
/// nested scope or call never reads an outer call's; recursion
/// is why they are here rather than on the callee.
SPP_EXP_CLS struct spp::asts::meta::CompTimeCallArgs {
  /// The function arguments: each parameter's value, by name.
  Map<
    Shared<IdentifierAst>, Unique<ExpressionAst>,
    utils::ptr::ptr_hash<Shared<IdentifierAst>>,
    utils::ptr::ptr_eq<Shared<IdentifierAst>>> FnArgs;

  /// The call's generic arguments, each as it resolves at the
  /// call site: a type's "TypeRef", a comp value's identity.
  /// What "Self" stands for at the call, if anything, follows
  /// the type arguments.
  Vec<Shared<TypeRef>> GnTypeArgs;
  Vec<analyse::scopes::CompId> GnCompArgs;

  /// The call's comp generic arguments by the parameter each
  /// binds ("n" for "get[5]()"), which the body of a "cmp fun"
  /// reads its comp parameters as.
  Vec<Pair<Shared<IdentifierAst>, analyse::scopes::CompId>> GnCompValues;

  /// Exchange contents with "other", each container keeping its
  /// buffers (a guard's slot is reused, see "Save").
  auto Swap(CompTimeCallArgs &other) -> void;

  /// Empty every container, keeping its buffers.
  auto Clear() -> void;
};

/// The kind of function a body belongs to, for the checks that
/// depend on it: a "ret" with a value, a "gen", a "?". "kOnce" is a
/// "GenOnce" coroutine's body as it is generated and checked to
/// yield: its "gen" leaves the body, which its caller finishes.
/// Analysed, the body is a "kCoroutine", code after a "gen" still
/// reachable ("GenExpressionAst::Diverges").
SPP_EXP_CLS enum class spp::asts::meta::FnKind { kSubroutine, kCoroutine, kOnce };

/// The function whose body is being worked on. Only a heavy
/// "MetaGuard" puts it back: set under a light one, it lasts past it.
SPP_EXP_CLS struct spp::asts::meta::FnContext {
  /// The scope of the surrounding function.
  Scope *EnclosingFnScope = nullptr;

  /// What is worked out about the body being analysed: a function's
  /// (a closure's is its function's), a "cmp" value's or a default's.
  /// Never null in a "CompilerMetaData": what is in no body goes into a
  /// table of its own.
  BodyFacts *Facts = nullptr;

  /// The keyword of the surrounding function ("fun", "cor"), which
  /// errors about a "ret" or "gen" in the wrong kind point at.
  TokenAst *EnclosingFnFlavour = nullptr;

  /// The kind of the surrounding function ("EnterFn" sets it from
  /// the keyword).
  FnKind EnclosingFnKind = FnKind::kSubroutine;

  /// The return type of the enclosing function type. Again needed
  /// for "ret" and "gen" type checking. Null in a closure with no
  /// written return type: its "ret"s, or a coroutine closure's
  /// "gen"s, agree on one ("ClosureRetJoin").
  Shared<TypeAst> EnclosingFnRetType;

  /// The "source" return type of the enclosing function type.
  /// Needed for "ret" and "gen" type checking error reporting.
  Shared<TypeAst> EnclosingFnSourceRetType;

  /// In a closure with no written return type, the join its "ret"s
  /// agree on its return type in, or a coroutine closure's "gen"s
  /// on its yield type ("type_join::TypeJoin"), as a "case"'s
  /// branches do; null anywhere else.
  TypeJoin *ClosureRetJoin = nullptr;

  /// Whether the enclosing function is a "cmp" compile time
  /// function or not. Required because "cmp" functions cannot
  /// call non-"cmp" functions in their body.
  TokenAst *EnclosingFnCmp = nullptr;
};

/// The place in a body, or in a declaration, being worked on, which
/// every "MetaGuard" puts back.
SPP_EXP_CLS struct spp::asts::meta::ExprContext {
  /// The current stage. This is tracked here for two reasons;
  /// one, helper functions have no notion of the stage they
  /// are called from. and two, some stage4 functions call a
  /// stage 7 ont-hit analysis, so there is some stage-dependent
  /// behaviour that might need to be enforced.
  CompilerStage CurrentStage = CompilerStage::kNone;

  /// When a function is being called with two overloads that
  /// differ only in their return type, we can provide a type
  /// that resolves this, maybe from a "let: Type = ...", or a
  /// "cmp: Type = ..." explicit designator.
  Shared<TypeRef> ReturnTypeOverloadResolverType;

  /// The type a value is worked out for, when it goes into something
  /// that has one: an assignment's left side, a "let" with its type
  /// written, what a "ret" returns.
  Shared<TypeAst> AssignmentTargetType;

  /// In stage 8, the value being worked out that the expression being checked is
  /// (or is made into): what it borrows is lent to that value's holder.
  analyse::utils::memory_state::HeldValue const *Value = nullptr;

  /// Where a "GenOnce" frame yielding a borrow, made for the value
  /// assigned to a borrow binding, is declared: that binding's scope, so
  /// the frame lives as long as the binding can borrow into it
  /// ("a = v[mut i]" in a branch, "a" outside it). Set and cleared with
  /// "AssignmentTargetType"; else "Scope::TemporaryHome". A "let" sets none:
  /// whether its binding is a borrow is known only after its value is.
  analyse::scopes::Scope *FrameHome = nullptr;

  /// The condition on a "case" ast, being propagated into the
  /// pattern analysis, where it might get combined into a
  /// method from the operator, like "==" creating ".eq()" on the
  /// condition.
  ExpressionAst *CaseCondition = nullptr;

  /// The subject of the surrounding "case", when it is a value
  /// the "case" can take (owned, not "Copy"), and what the branch
  /// being checked does with it on its match edge.
  VariableSymbol *CaseSubject = nullptr;
  SubjectOnMatch CaseSubjectOnMatch = SubjectOnMatch::kKeep;

  /// Checking a value evaluated at compile time (a "cmp"'s value):
  /// nothing it makes exists at run time, so no temporary of it is
  /// dropped.
  bool InCompTimeValue = false;

  /// The scope a default value is written in, while one is
  /// analysed: its function's or class's. It is copied into the
  /// calls and object initializers that leave it out, so it
  /// cannot name a parameter or leave the code it is run in
  /// ("default_values"), and makes no "GenOnce" frame where it
  /// is written: each copy makes its own. Not set in the body of
  /// a closure in one ("EnterFn").
  Scope const *DefaultValueScope = nullptr;

  /// The explicit type, if provided, on a "let" statement,
  /// carried forward for local variable asts to analyse values
  /// against.
  Shared<TypeAst> LetStatementExplicitType;

  /// The value on a let statement, carried forward for local
  /// variables to manage destructuring for.
  ExpressionAst *LetStatementValue = nullptr;

  /// Whether the "let" statement was for the uninitialized
  /// "let x: Type", so local variables don't try to get a value
  /// that's not there.
  bool LetStatementFromUninitialized = false;

  /// The loops around what is being analysed, outermost first, each
  /// with the join its "exit"s agree on their type in
  /// ("type_join::TypeJoin": onto what the loop is assigned to, if
  /// anything, as a "case"'s branches do). An "exit" or "skip" counts
  /// back from the innermost; a function or closure body starts with
  /// none, as it does not run in the loop it is written in.
  Vec<Pair<LoopExpressionAst*, TypeJoin*>> EnclosingLoops;

  /// There are some instances where we want to analyse a type
  /// but not the generics attached to it, so allow that. Both
  /// callers analyse "WithoutGns()" already; this also stops the
  /// type solving the arguments not written, which an object
  /// initializer infers later from its attributes, at any depth
  /// of a namespaced type ("ns::Vec").
  bool SkipTypeAnalysisGnChecks = false;

  /// The overriding type scope to analyse a type in. This is
  /// used for example from a type unary expression to provide
  /// the namespace scope for the type identifier ast.
  Scope *TypeAnalysisTypeScope = nullptr;

  /// There are some instances where "moving" the value under
  /// a deref is allowed, because a move doesn't actually happen,
  /// but it appears to, for example with "a@ = 1".
  bool AllowMoveDeref = false;

  /// In stage 11, the slot of what the value goes into.
  llvm::Value *LlvmAssignmentTarget = nullptr;

  /// Stage 11 equivalent of the case condition above, needed
  /// for the case branches and patterns to interact with the
  /// condition, forming expressions and destructures etc.
  llvm::Value *LlvmCaseCondition = nullptr;

  /// Loop tracking information during stage 11, for nested
  /// loops and control flow.
  Vec<LlvmLoopInfo> LlvmLoopStack;

  /// The outermost call a comp-time evaluation started from. An
  /// error raised while a nested call is evaluated (std's
  /// arithmetic, an intrinsic) reports here, where the user wrote
  /// the expression.
  Ast const *CompTimeCallSite = nullptr;

  /// Ignore access modifier violations during analysis. This is
  /// for when certain asts map to functions private on STD types,
  /// so they can't manually be called, only mapped onto.
  bool IgnoreAccessModifierViolations = false;

  /// A monomorphization helper, to prevent constraints being
  /// checked for a generic-substituted type.
  /// Todo: Why is this needed (it IS needed).
  bool SkipSubstitutedConstraintChecks = false;

  /// Set while a generator's or a function type's generic arguments
  /// are analysed, all the way down: they name a borrow (a yield, a
  /// parameter) without a value of the type storing it, so a borrow
  /// may be one of them, where elsewhere it is E2. Also set while an
  /// instance is made: its types are substituted, not written, and a
  /// borrow in them was judged where it was written ("T" bound to
  /// "&Str" in "Iterator[&Str]" gives its "nth" an "Opt[&Str]").
  bool AllowBorrowedTypeArgs = false;

  /// Set while the identifier a spread, an element access ("xs.0") or a fold
  /// operand is made of is analysed: there a pack may be named whole. Anywhere
  /// else it is "a pack is not a value".
  bool AllowPackWhole = false;

  /// Set while the left-hand side of a static member access is analysed: there
  /// a name may be a namespace ("std" in "std::x"). Anywhere else a name that
  /// is only a namespace is no value, so it is an unknown identifier.
  bool AllowNamespaceName = false;

  /// The coroutine being generated into, for "gen" and "ret"
  /// to interact with in stage 11.
  Shared<codegen::LlvmGenerator> LlvmGenerator;

  /// How many temporaries were held ("codegen::TemporaryDepth") as
  /// the body being generated began: a "ret" drops those after it.
  std::size_t TemporaryBase = 0;
};

/// The context passed between asts. A field belongs to the struct
/// that says when it is put back: "FnContext", "ExprContext", or this
/// one, for what no guard restores as it was.
SPP_EXP_CLS struct spp::asts::meta::CompilerMetaData : FnContext, ExprContext {
  /// The arguments of the "cmp" call being evaluated. Every guard
  /// starts with none, and puts back the outer call's.
  CompTimeCallArgs CompTimeCall;

  /// What evaluating at compile time gave. Carried up, so no guard
  /// restores it.
  Unique<ExpressionAst> CompTimeResult;

  /// Whether a comp-time "ret" has run, so the blocks and loops
  /// around it stop. Carried up, as "CompTimeResult" is, so no
  /// guard restores it; a comp-time function call is its own
  /// frame and saves and restores it around its body.
  bool CompTimeReturned = false;

  /// Track whether we are in a S++ test harness ie is the module
  /// in the "tst" folder not "src". Used to prevent certain
  /// actions. Not context: it is set per module as each is booted
  /// (and when a module's pending defaults are analysed), so no
  /// guard restores it and "CleanContextGuard" leaves it alone.
  bool IsTestHarness = false;

private:
  /// What a guard puts back.
  struct Saved {
    FnContext Fn;
    ExprContext Expr;
    CompTimeCallArgs CompTimeCall;
  };

  /// A slot per guard alive, and those of guards gone: a slot is
  /// used again, with its buffers, as guards are on hot paths.
  Vec<Saved> _History;

  /// How many slots are in use.
  std::size_t _Depth = 0;

  /// The facts of what is in no body ("Facts").
  Shared<BodyFacts> _OwnFacts;

public:
  CompilerMetaData();

  /// Clear what is known of where the value goes: what is analysed
  /// next is not what the enclosing expression is assigned to.
  /// Pair it with a "MetaGuard", which puts it back.
  auto ClearAssignmentTarget() -> void;

  /// Enter a function's body (a subroutine's, a coroutine's or a
  /// closure's): its keyword and kind, its return type ("ret") and
  /// that type as written (errors), and its scope; no closure join.
  /// What only some bodies set (a "cmp", a join, the temporaries'
  /// base, the generator) is set after. Pair it with a heavy
  /// "MetaGuard".
  auto EnterFn(
    Opt<TokenAst&> flavour, Shared<TypeAst> ret_type, Shared<TypeAst> source_ret_type, Scope &scope) -> void;

private:
  friend struct MetaGuard;
  friend struct CleanContextGuard;

  /// Start "FnContext" and "ExprContext" afresh, in the same stage
  /// ("CleanContextGuard").
  auto ResetContext() -> void;

  /// Save what a guard puts back: "ExprContext", and with "heavy"
  /// "FnContext" too. Only through a "MetaGuard", so a raised error
  /// unwinds it, and the same "heavy" reaches both.
  SPP_ATTR_HOT auto Save(bool heavy) -> void;

  /// Put back what "Save" took.
  SPP_ATTR_HOT auto Restore(bool heavy) -> void;
};

/// A scoped guard to prevent the desync of "Save"/"Restore"
/// when a catchable error raises between the two. Given the
/// scope exits at the error, we can call "Restore" there,
/// re-syncing the differences.
SPP_EXP_CLS struct spp::asts::meta::MetaGuard {
  /// Propagate the "heavy" tag into the "Restore" call for
  /// consistency.
  explicit MetaGuard(CompilerMetaData &meta, bool heavy = false);

  /// Destructor restores the context with the stored "heavy"
  /// tag.
  ~MetaGuard();

  /// No copying or assignment.
  MetaGuard(MetaGuard const &) = delete;
  auto operator=(MetaGuard const &) -> MetaGuard& = delete;

private:
  /// The meta context to restore to.
  CompilerMetaData *_Meta;

  /// Whether to restore "FnContext" too.
  bool _Heavy;
};

/// A context in which no analysis is under way, while this lives: for
/// an analysis started from inside another that is not part of it (an
/// alias's target, or an instance, first needed partway through a
/// body). All of the outer context is put back after, the function's
/// included, as the rest of its body is still to be analysed.
SPP_EXP_CLS struct spp::asts::meta::CleanContextGuard {
  explicit CleanContextGuard(CompilerMetaData &meta);

private:
  MetaGuard _Outer;
};
