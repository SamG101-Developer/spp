module;
#include <spp/macros.hpp>

module spp.asts.unary_expression_operator_ast;
import spp.analyse.utils.body_facts;
import spp.asts.expression_ast;
import spp.asts.unary_expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::UnaryExpressionOperatorAst::UnaryExpressionOperatorAst() = default;
spp::asts::UnaryExpressionOperatorAst::~UnaryExpressionOperatorAst() = default;

auto spp::asts::UnaryExpressionOperatorAst::Operand() const -> ExpressionAst* {
  return Of != nullptr ? Of->Expr.get() : nullptr;
}

auto spp::asts::UnaryExpressionOperatorAst::RebuildsOperand() const -> bool {
  // Most operators work on their analysed operand.
  return false;
}

auto spp::asts::UnaryExpressionOperatorAst::WalksOperand(
  CompilerMetaData const &meta) const -> bool {
  // The expression walks the operand, unless it was never
  // analysed in place, or what the operator was lowered to is
  // over it.
  return RebuildsOperand() or meta.Facts->Lowered.Find(*this).has_value();
}

auto spp::asts::UnaryExpressionOperatorAst::ReadExpr(
  ExprSubst const &) const -> Unique<UnaryExpressionOperatorAst> {
  // An operator holding nothing analysed is read as it is.
  return AstClone(this);
}
SPP_MOD_END
