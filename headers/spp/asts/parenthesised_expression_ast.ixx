module;
#include <spp/macros.hpp>

export module spp.asts.parenthesised_expression_ast;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(ParenthesisedExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::ParenthesisedExpressionAst final : PrimaryExpressionAst {
  SPP_AST_KEY_FUNCTIONS(ParenthesisedExpressionAst);

  /// The "(" token starting the parenthesised expression.
  lex::Token TokL;

  /// The expression enclosed in parentheses.
  Unique<ExpressionAst> Expr;

  /// The ")" token ending the parenthesised expression.
  lex::Token TokR;

  explicit ParenthesisedExpressionAst(
    lex::Token tok_open_paren,
    decltype(Expr) &&expr,
    lex::Token tok_close_paren);

  ~ParenthesisedExpressionAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};
