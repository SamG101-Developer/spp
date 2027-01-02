module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_keyword_not_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorKeywordNotAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorKeywordNotAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorKeywordNotAst);

  /// The "." token that indicates a member access operation.
  lex::Token TokDot;

  /// The "not" token that indicates a keyword not operation.
  lex::Token TokNot;

  PostfixExpressionOperatorKeywordNotAst(
    lex::Token tok_dot,
    lex::Token tok_not);

  ~PostfixExpressionOperatorKeywordNotAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

};
