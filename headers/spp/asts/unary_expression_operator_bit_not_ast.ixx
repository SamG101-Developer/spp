module;
#include <spp/macros.hpp>

export module spp.asts.unary_expression_operator_bit_not_ast;
import spp.asts.ast_kind;
import spp.asts.unary_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(UnaryExpressionOperatorBitNotAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::UnaryExpressionOperatorBitNotAst final : UnaryExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(UnaryExpressionOperatorBitNotAst);

  /// The "~" token, complementing the bits of the operand.
  Unique<TokenAst> TokBitNot;

  explicit UnaryExpressionOperatorBitNotAst(
    decltype(TokBitNot) &&tok_bit_not);

  ~UnaryExpressionOperatorBitNotAst() override;

  SPP_ATTR_NODISCARD auto WalksOperand() const -> bool override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  auto EvaluateCompTime(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto InferType(ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Unique<UnaryExpressionOperatorAst> override;

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

private:
  /// The "bit_not" call the operator maps to, over the operand.
  Shared<PostfixExpressionAst> _MappedFn;
};
