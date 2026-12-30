module;
#include <spp/macros.hpp>

module spp.asts.postfix_expression_operator_ast;
import spp.analyse.utils.body_facts;
import spp.asts.expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorAst::PostfixExpressionOperatorAst() = default;

spp::asts::PostfixExpressionOperatorAst::~PostfixExpressionOperatorAst() = default;

auto spp::asts::PostfixExpressionOperatorAst::Lhs() const -> ExpressionAst* {
  return Of != nullptr ? &Of->Operand() : nullptr;
}

auto spp::asts::PostfixExpressionOperatorAst::RebuildsOperand() const -> bool {
  // Most operators work on their analysed operand.
  return false;
}

auto spp::asts::PostfixExpressionOperatorAst::OnceFrame(
  CompilerMetaData const &meta) const -> IdentifierAst const* {
  // The frame of the call it was lowered to, if it was.
  const auto lowered = meta.Facts->Lowered.Find(*this);
  auto const *const call = lowered ? lowered->Node->To<PostfixExpressionAst>() : nullptr;
  return call != nullptr ? call->Op->OnceFrame(meta) : nullptr;
}

auto spp::asts::PostfixExpressionOperatorAst::WalksOperand(
  CompilerMetaData const &meta) const -> bool {
  // The expression walks the operand, unless it was
  // never analysed in place, or what the operator was
  // lowered to is over it.
  return RebuildsOperand() or meta.Facts->Lowered.Find(*this).has_value();
}

auto spp::asts::PostfixExpressionOperatorAst::ExprParts() const -> Vec<IdentifierAst*> {
  return {};
}

auto spp::asts::PostfixExpressionOperatorAst::ReadExpr(
  ExprSubst const &) const -> Unique<PostfixExpressionOperatorAst> {
  // Default implementation that the non-specialized
  // postfix expression operators will use.
  return AstClone(this);
}

SPP_MOD_END
