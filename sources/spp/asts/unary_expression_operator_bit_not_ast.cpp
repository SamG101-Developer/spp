module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.unary_expression_operator_bit_not_ast;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.operator_desugaring;
import spp.asts.expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::UnaryExpressionOperatorBitNotAst::UnaryExpressionOperatorBitNotAst(
  decltype(TokBitNot) &&tok_bit_not) :
  TokBitNot(std::move(tok_bit_not)) {
}

spp::asts::UnaryExpressionOperatorBitNotAst::~UnaryExpressionOperatorBitNotAst() = default;

auto spp::asts::UnaryExpressionOperatorBitNotAst::PosStart() const -> std::size_t {
  // Use the "~" token.
  return TokBitNot->PosStart();
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::PosEnd() const -> std::size_t {
  // Use the "~" token.
  return TokBitNot->PosEnd();
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<UnaryExpressionOperatorBitNotAst>(
    AstClone(TokBitNot));
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokBitNot);
  SPP_STRING_END;
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Map "~x" to "x.bit_not()", over the operand the expression has
  // analysed. The method comes from the "BitNot" operator class, so
  // a type without it is reported as the missing method.
  auto const &method = analyse::utils::operator_desugaring::kUnMethods.at(TokBitNot->TokenType);
  meta.Facts->Lowered.Set(*this, {analyse::utils::operator_desugaring::MapToMethodCall(
    *this, *Operand, PosStart(), method, Vec<Unique<ExpressionAst>>(), sm, meta)});
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // Before analysis maps it onto a call (a comp argument waiting
  // for the sup scopes), it keeps its operand's type, which is
  // the "BitNot" class's default "Ret".
  const auto lowered = meta.Facts->Lowered.Find(*this);
  return lowered ? lowered->Node->InferTypeRef(sm, meta) : Operand->InferTypeRef(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::ReadExpr(
  ExprSubst const &) const -> Unique<UnaryExpressionOperatorAst> {
  // Read as written, to be lowered over the substituted operand.
  return MakeUnique<UnaryExpressionOperatorBitNotAst>(AstClone(TokBitNot));
}

SPP_MOD_END
