module;
#include <spp/macros.hpp>

export module spp.asts.case_expression_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CaseExpressionAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::pattern_solver, struct MatchPlan);
use(spp::asts, struct CaseExpressionBranchAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// Represents conditional branching, either if-like or
/// switch-like. If the "of" keyword follows the condition,
/// pattern matching is used, by combining the condition with
/// the partial fragments that are the branches.
SPP_EXP_CLS struct spp::asts::CaseExpressionAst final : PrimaryExpressionAst {
  SPP_AST_KEY_FUNCTIONS(CaseExpressionAst);

  /// The "case" keyword token.
  Unique<TokenAst> TokCase;

  /// The expression being matched against the branches. For
  /// pattern matching it may not be boolean (but combined
  /// with the partial fragments it will be). Otherwise, the
  /// expression itself must be boolean.
  Unique<ExpressionAst> Cond;

  /// The optional "of" keyword, indicating pattern matching
  /// against partial fragments.
  Unique<TokenAst> TokOf;

  /// The branches of the case expression. Symbols can be
  /// created inside the "case" expression scope, available to
  /// all branches, if need be.
  Vec<Unique<CaseExpressionBranchAst>> Branches;

  /// Set when this "case" was desugared from an "is" expression
  /// ("x is T(..)"), whose two branches yield "true" and
  /// "false".
  bool LoweredFromIsExpr = false;

  /// Set when this "case" is the lowering of the "?" operator,
  /// whose value branch yields the operand's value and whose
  /// "else" branch returns.
  bool LoweredFromTryOperator = false;

  /// Set when nothing takes this "case"'s value (a statement, a
  /// loop body's final one: "expr_utils::MarkValueDiscarded"). Its
  /// branches need not agree on a type: each one's value is
  /// discarded, and dropped as that ("expr_utils::DiscardValue").
  bool ValueDiscarded = false;

  /// Record the drops that need to take place when no branches match. This is
  /// only applicable for non-exhaustive "case of" blocks.
  struct {
    Vec<analyse::utils::drop_utils::OwnedValue> FallThrough;
  } _Drops;

  CaseExpressionAst(
    decltype(TokCase) &&tok_case,
    decltype(Cond) &&cond,
    decltype(TokOf) &&tok_of,
    decltype(Branches) &&branches);

  ~CaseExpressionAst() override;

  static auto NewNonPatternMatch(
    decltype(TokCase) &&tok_case,
    decltype(Cond) &&cond,
    Unique<InnerScopeExpressionAst> &&first,
    decltype(Branches) &&branches)
    -> Unique<CaseExpressionAst>;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// What this "case" matches and does with its subject using
  /// the pattern solver. It's worked out when Stage 7 analyses
  /// it, and read by every later stage.
  auto Plan(
    ScopeManager &sm, CompilerMetaData &meta) -> MatchPlan const&;

  /// A "case" diverges when nothing falls through it and every
  /// branch that can match diverges. Its type alone misses one in
  /// statement position, which is never typed "!".
  SPP_ATTR_NODISCARD auto Diverges(
    ScopeManager &sm, CompilerMetaData &meta) -> bool override;

private:
  /// See "Plan". Not carried by "Clone": a copy is analysed afresh.
  Shared<MatchPlan> _Plan;

  /// The subject's type, before any branch narrowed it, and its
  /// hidden borrow ("pattern_solver::DeclareSubjectValue"), declared
  /// before the branches compare it.
  Shared<TypeAst> _SubjectType;

  /// The type the branches agreed on at stage 7 ("case_utils::JoinBranches"), as written and resolved, so neither
  /// inference afterwards nor codegen joins the branches again. Null for a discarded "case", which joins nothing.
  Shared<TypeAst> _AgreedType;
  Shared<TypeRef> _AgreedRef;
  Shared<VariableSymbol> _SubjectValue;

  /// The "case" is over a temporary that falling through every
  /// branch keeps, so it is dropped on that path.
  bool _KeepsTemporaryOnFallThrough = false;

  /// The subject as written, while "_SubjectLet" holds it and "Cond"
  /// names that. Printed in place of "Cond", and analysed again from.
  Unique<ExpressionAst> _WrittenCond;

  /// A subject that is no place, held by a hidden "$case" let in the
  /// "case"'s scope when a destructuring pattern takes it apart: each
  /// pattern then clones a name, not the analysed expression, which
  /// would be analysed and checked a second time. A temporary of the
  /// condition's, so it is dropped where the subject was.
  Unique<LetStatementInitializedAst> _SubjectLet;

  /// Hoist the subject into "_SubjectLet", if a pattern needs it.
  auto _HoistSubject(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Whether control can fall through every branch: from the plan once
  /// there is one, else unless the last branch is an "else".
  SPP_ATTR_NODISCARD auto _FallsThrough() const -> bool;
};
