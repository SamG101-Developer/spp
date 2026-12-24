module;
#include <spp/macros.hpp>

export module spp.asts.case_expression_branch_ast;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.memory_state;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.mixins.type_inferrable_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CaseExpressionBranchAst);
use(spp::analyse::utils::memory_state, struct ScopeSnapshot);
use(spp::analyse::utils::pattern_solver, struct BranchPlan);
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

  /// What checking the branch told its "case", which joins its paths:
  /// the states just before and just after the guard ran (the patterns'
  /// own effects are in both; none without a guard), and whether the
  /// body diverges.
  struct Checked {
    Opt<ScopeSnapshot> BeforeGuard, AfterGuard;
    bool Diverges = false;
  };

  /// Stage 8, called by the "case" alone. "drops_bindings": whether the
  /// patterns' bindings are dropped at the branch's end. A lowered
  /// "is"'s are not, being views of its subject, handed on to the
  /// statement it is in.
  auto CheckMemory(
    bool drops_bindings, ScopeManager &sm, CompilerMetaData &meta) -> Checked;

  /// Code generation, called by the "case" alone: "plan" is its plan,
  /// and "tests" what this branch's patterns test.
  auto CodeGen(
    MatchPlan const &plan, BranchPlan const &tests, ScopeManager &sm,
    CompilerMetaData &meta, LlvmCtx &ctx) -> void;

  /// Compile-time evaluation, called by the "case" alone: the body's
  /// value if the branch matches, else no result.
  auto EvaluateMatch(
    MatchPlan const &plan, BranchPlan const &tests, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Whether its body never reaches its end.
  SPP_ATTR_NODISCARD auto Diverges(ScopeManager &sm, CompilerMetaData &meta) -> bool;

  /// Whether the branch tests the condition itself: the first branch of
  /// a "case" without "of", which has no operator and an expression
  /// pattern ("true"), taken when the condition is true.
  SPP_ATTR_NODISCARD auto TestsConditionDirectly() const -> bool;

  /// Whether the branch compares the subject ("== x"), rather than
  /// matching it with "is".
  SPP_ATTR_NODISCARD auto ComparesSubject() const -> bool;

private:
  /// The block an edge passing this branch over leads to: "next_bb",
  /// or one dropping "drops" (the edge's) first.
  auto _EdgeToNext(
    Vec<analyse::utils::drop_utils::OwnedValue> const &drops, llvm::Twine const &name,
    llvm::BasicBlock *next_bb, ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::BasicBlock*;

  /// Save the generated combined pattern expressions for
  /// codegen, without re-walking asts and scopes, which messes
  /// up the scope manager's alignment.
  Vec<Unique<BinaryExpressionAst>> _MappedPatFns;

  /// The pattern this branch binds only once its tags are checked: a
  /// single destructure of a borrowed member ("is &T(..)"), whose
  /// payload is a pointer that is null in another member. None when
  /// the branch binds eagerly ("_CodegenCombinePatterns").
  SPP_ATTR_NODISCARD auto _LazyBindingPattern(BranchPlan const &tests) const -> CasePatternVariantAst*;

  /// With multiple patterns, the llvm value is a logical OR of
  /// all the pattern matches (analysis guarantees they are all
  /// boolean). With 1 pattern, such as case-of patterns, its
  /// codegen is returned directly.
  auto _CodegenCombinePatterns(
    MatchPlan const &plan, BranchPlan const &tests, ScopeManager &sm,
    CompilerMetaData &meta, LlvmCtx &ctx) const -> llvm::Value*;
};
