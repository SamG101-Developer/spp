module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_slice_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorSliceAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TokenAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorSliceAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorSliceAst);

  /// The "[" token that starts the slice expression.
  Unique<TokenAst> TokL;

  /// The optional "mut" token, making the slice mutable.
  Unique<TokenAst> TokMut;

  /// The lower bound expression used for the slice.
  Unique<ExpressionAst> ExprLBound;

  /// The "to" keyword, separating the bounds of the slice.
  Unique<TokenAst> TokTo;

  /// The upper bound expression used for the slice.
  Unique<ExpressionAst> ExprRBound;

  /// The "]" token that ends the slice expression.
  Unique<TokenAst> TokR;

  PostfixExpressionOperatorSliceAst(
    decltype(TokL) &&tok_l,
    decltype(TokMut) &&tok_mut,
    decltype(ExprLBound) &&expr_l_bound,
    decltype(TokTo) &&tok_to,
    decltype(ExprRBound) &&expr_r_bound,
    decltype(TokR) &&tok_r);

  ~PostfixExpressionOperatorSliceAst() override;

  /// Lower the slice to the method for the bounds it has: "s[5 to 7]"
  /// is "s.slice_ref(5, 7)", and "s[mut 5 to]" is
  /// "s.slice_mut_from(5)".
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> override;
};
