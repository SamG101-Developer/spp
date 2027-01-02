module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_slice_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorSliceAst);
use(spp::asts, struct ExpressionAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorSliceAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorSliceAst);

  /// The "[" token that starts the slice expression.
  lex::Token TokL;

  /// The optional "mut" token, making the slice mutable.
  lex::Token TokMut;

  /// The lower bound expression used for the slice.
  Unique<ExpressionAst> ExprLBound;

  /// The upper bound expression used for the slice.
  Unique<ExpressionAst> ExprRBound;

  /// The "]" token that ends the slice expression.
  lex::Token TokR;

  PostfixExpressionOperatorSliceAst(
    lex::Token tok_l,
    lex::Token tok_mut,
    decltype(ExprLBound) &&expr_l_bound,
    decltype(ExprRBound) &&expr_r_bound,
    lex::Token tok_r);

  ~PostfixExpressionOperatorSliceAst() override;

  /// Lower the slice to the method for the bounds it has: "s[5 to 7]"
  /// is "s.slice_ref(5, 7)", and "s[mut 5 to]" is
  /// "s.slice_mut_from(5)".
  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
