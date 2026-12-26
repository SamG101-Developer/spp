module;
#include <spp/macros.hpp>

export module spp.asts.case_pattern_variant_expression_ast;
import spp.asts.ast_kind;
import spp.asts.case_pattern_variant_ast;
import spp.utils.types;
import std;

use_common(CasePatternVariantExpressionAst);
use(spp::asts, struct ExpressionAst);

SPP_EXP_CLS struct spp::asts::CasePatternVariantExpressionAst final : CasePatternVariantAst {
  SPP_AST_KEY_FUNCTIONS(CasePatternVariantExpressionAst);

  /// The expression matched against the condition from the
  /// "case" statement: "true", for a "case" without "of", or what
  /// the subject is compared with ("== x"), where the branch lowers
  /// this to the comparison.
  Unique<ExpressionAst> Expr;

  explicit CasePatternVariantExpressionAst(
    decltype(Expr) &&expr);

  ~CasePatternVariantExpressionAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
