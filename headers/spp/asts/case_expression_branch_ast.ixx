module;
#include <spp/macros.hpp>

export module spp.asts.case_expression_branch_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.mixins.type_inferrable_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CaseExpressionBranchAst);
use(spp::analyse::utils::memory_state, struct ScopeSnapshot);
use(spp::analyse::utils::pattern_solver, struct MatchPlan);
use(spp::asts, struct BinaryExpressionAst);
use(spp::asts, struct CasePatternVariantAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct PatternGuardAst);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

/// A branch on a "case" block. It contains the patterns to
/// match the "case" expression against, can be "guarded", and
/// contains the body of the block.
SPP_EXP_CLS struct
  spp::asts::CaseExpressionBranchAst final : Ast, mixins::TypeInferrableAst {
  SPP_AST_KEY_FUNCTIONS(CaseExpressionBranchAst);

  /// The optional comparison operator, for pattern matching
  /// branches like "== 123 { ... }".
  Unique<TokenAst> Op;

  /// The patterns this branch matches against. There can be
  /// more than 1 for non-destructuring operations.
  Vec<Unique<CasePatternVariantAst>> Patterns;

  /// The optional guard, a boolean expression that must be
  /// true, for destructuring patterns only.
  Unique<PatternGuardAst> Guard;

  /// The statements executed if the branch matches.
  Unique<InnerScopeExpressionAst> Body;

  /// There are 3 ways out of a case branch: either the pattern never matched
  /// (but bindings may have been introduced); the guard after the matched
  /// patterns is false (again pattern bindings could exist); or the end of the
  /// branch is reached normally.
  struct {
    Vec<analyse::utils::drop_utils::OwnedValue> End;
    Vec<analyse::utils::drop_utils::OwnedValue> BadMatch;
    Vec<analyse::utils::drop_utils::OwnedValue> BadGuard;
  } _Drops;

  CaseExpressionBranchAst(
    decltype(Op) &&op,
    decltype(Patterns) &&patterns,
    decltype(Guard) &&guard,
    decltype(Body) &&body);

  ~CaseExpressionBranchAst() override;

  /// An "else" branch running "body", as a lowering makes one; "op"
  /// (if not null) gives it a position of its own to be named by.
  static auto Else(decltype(Body) &&body, decltype(Op) &&op) -> Unique<CaseExpressionBranchAst>;

  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(
    ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// The plan of the "case" this branch is in, and where this branch
  /// is in it: the tests its patterns make are read from there.
  auto UsePlan(MatchPlan const &plan, std::size_t index) -> void;

  /// Whether the branch tests the condition itself: the first branch of
  /// a "case" without "of", which has no operator and an expression
  /// pattern ("true"), taken when the condition is true.
  SPP_ATTR_NODISCARD auto TestsConditionDirectly() const -> bool;

  /// Whether the branch compares the subject ("== x"), rather than
  /// matching it with "is".
  SPP_ATTR_NODISCARD auto ComparesSubject() const -> bool;

  /// Whether this branch drops its patterns' bindings at its end,
  /// set by its "case": not for a lowered "is", whose bindings are
  /// views of its subject, handed on to the statement it is in.
  auto SetDropsBindings(bool patterns) -> void;

  /// The states just before and just after the guard ran, as stage
  /// 8 last left them (the patterns' own effects are in both); none
  /// without a guard.
  SPP_ATTR_NODISCARD auto StateBeforeGuard() const
    -> analyse::utils::memory_state::ScopeSnapshot const*;

  SPP_ATTR_NODISCARD auto StateAfterGuard() const
    -> analyse::utils::memory_state::ScopeSnapshot const*;

  /// Whether the body diverges, as stage 8 last worked it out.
  SPP_ATTR_NODISCARD auto BodyDiverges() const -> bool;

  /// See "_KeepsTemporary".
  auto SetKeepsTemporary(bool keeps) -> void;
  SPP_ATTR_NODISCARD auto KeepsTemporary() const -> bool;

private:
  /// The block an edge passing this branch over leads to: "next_bb",
  /// or one dropping "drops" (the edge's, in "_Drops") first.
  auto _EdgeToNext(
    Vec<analyse::utils::drop_utils::OwnedValue> const &drops, llvm::Twine const &name,
    llvm::BasicBlock *next_bb, ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::BasicBlock*;

  /// Save the generated combined pattern expressions for
  /// codegen, without re-walking asts and scopes, which messes
  /// up the scope manager's alignment.
  Vec<Unique<BinaryExpressionAst>> _MappedPatFns;

  /// See "UsePlan". Not carried by "Clone": a copy is analysed afresh.
  MatchPlan const *_CasePlan = nullptr;
  std::size_t _CaseIndex = 0;

  /// See "SetDropsBindings". Not carried by "Clone": a copy's "case" sets them again.
  bool _DropsPatternBindings = false;

  /// See "StateAfterGuard". Not carried by "Clone": read only by the
  /// "case" analysing this branch, straight after.
  Shared<analyse::utils::memory_state::ScopeSnapshot> _StateBeforeGuard;
  Shared<analyse::utils::memory_state::ScopeSnapshot> _StateAfterGuard;
  bool _BodyDiverges = false;

  /// The "case" is over a temporary this branch does not take: it
  /// is dropped at the branch's end, or where the branch is left
  /// early ("meta->LlvmCaseTemporary").
  bool _KeepsTemporary = false;

  /// The pattern this branch binds only once its tags are checked: a
  /// single destructure of a borrowed member ("is &T(..)"), whose
  /// payload is a pointer that is null in another member. None when
  /// the branch binds eagerly ("_CodegenCombinePatterns").
  SPP_ATTR_NODISCARD auto _LazyBindingPattern() const -> CasePatternVariantAst*;

  /// With multiple patterns, the llvm value is a logical OR of
  /// all the pattern matches (analysis guarantees they are all
  /// boolean). With 1 pattern, such as case-of patterns, its
  /// codegen is returned directly.
  auto _CodegenCombinePatterns(
    ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) const -> llvm::Value*;
};
