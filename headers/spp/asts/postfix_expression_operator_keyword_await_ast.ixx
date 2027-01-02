module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_keyword_await_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorKeywordAwaitAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorKeywordAwaitAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorKeywordAwaitAst);

  /// The "." token that indicates a member access operation.
  lex::Token TokDot;

  /// The "await" token that indicates a keyword await operation.
  lex::Token TokAwait;

  PostfixExpressionOperatorKeywordAwaitAst(
    lex::Token tok_dot,
    lex::Token tok_await);

  ~PostfixExpressionOperatorKeywordAwaitAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
