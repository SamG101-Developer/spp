module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_keyword_await_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorKeywordAwaitAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct TokenAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorKeywordAwaitAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorKeywordAwaitAst);

  /// The "." token that indicates a member access operation.
  Unique<TokenAst> TokDot;

  /// The "await" token that indicates a keyword await operation.
  Unique<TokenAst> TokAwait;

  PostfixExpressionOperatorKeywordAwaitAst(
    decltype(TokDot) &&tok_dot,
    decltype(TokAwait) &&tok_await);

  ~PostfixExpressionOperatorKeywordAwaitAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> override;
};
