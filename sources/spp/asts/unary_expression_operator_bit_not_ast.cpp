module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.unary_expression_operator_bit_not_ast;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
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
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::UnaryExpressionOperatorBitNotAst::UnaryExpressionOperatorBitNotAst(
  decltype(TokBitNot) &&tok_bit_not) :
  TokBitNot(std::move(tok_bit_not)),
  _MappedFn(nullptr) {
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
  // A clone shares the mapped call, as a binary expression's does:
  // one walked where this stands is not analysed again.
  auto ast = MakeUnique<UnaryExpressionOperatorBitNotAst>(
    AstClone(TokBitNot));
  ast->_MappedFn = _MappedFn;
  return ast;
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokBitNot);
  SPP_STRING_END;
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Analysed already: a clone shares the mapped call ("Clone").
  if (_MappedFn != nullptr) { return; }

  // Map "~x" to "x.bit_not()", over the operand the expression has
  // analysed. The method comes from the "BitNot" operator class, so
  // a type without it is reported as the missing method.
  auto const &method = analyse::utils::operator_desugaring::kUnMethods.at(TokBitNot->TokenType);
  _MappedFn = analyse::utils::operator_desugaring::MapToMethodCall(
    *this, *Operand, PosStart(), method, Vec<Unique<ExpressionAst>>(), sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // The call walks the operand ("WalksOperand").
  _MappedFn->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Generated as the call, as a binary operator is: "~x" on an
  // integer is "S32::bit_not(x)", whose intrinsic body inlines to
  // a single "xor x, -1".
  return _MappedFn->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Folded as the call: "bit_not" is a "cmp" function on the
  // numbers and "Bool".
  _MappedFn->EvaluateCompTime(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::InferType(
  ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> {
  // Before analysis maps it onto a call (a comp argument waiting
  // for the sup scopes), it keeps its operand's type, which is
  // the "BitNot" class's default "Ret".
  return _MappedFn != nullptr ? _MappedFn->InferType(sm, meta) : Operand->InferType(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *meta) -> TypeRef {
  return _MappedFn != nullptr ? _MappedFn->InferTypeRef(sm, meta) : Operand->InferTypeRef(sm, meta);
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::ReadExpr(
  ExprSubst const &) const -> Unique<UnaryExpressionOperatorAst> {
  // Read without the mapped call, which was made over the operand
  // before it was substituted.
  return MakeUnique<UnaryExpressionOperatorBitNotAst>(AstClone(TokBitNot));
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::IsAllowedInDefault() const -> bool {
  // A call over its operand, which the expression checks.
  return true;
}

auto spp::asts::UnaryExpressionOperatorBitNotAst::WalksOperand() const -> bool {
  // Checked through "bit_not", over the operand.
  return true;
}

SPP_MOD_END
