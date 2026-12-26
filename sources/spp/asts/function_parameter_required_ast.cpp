module;
#include <spp/macros.hpp>

module spp.asts.function_parameter_required_ast;
import spp.asts.ast;
import spp.asts.local_variable_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.orderable;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::FunctionParameterRequiredAst::FunctionParameterRequiredAst(
  decltype(Var) &&var,
  decltype(TokColon) &&tok_colon,
  Shared<TypeAst> type) :
  FunctionParameterAst(
    std::move(var), std::move(tok_colon), std::move(type),
    utils::OrderableTag::kRequiredParam) {
}

spp::asts::FunctionParameterRequiredAst::~FunctionParameterRequiredAst() = default;

auto spp::asts::FunctionParameterRequiredAst::PosStart() const -> std::size_t {
  // Use the variable.
  return Var->PosStart();
}

auto spp::asts::FunctionParameterRequiredAst::PosEnd() const -> std::size_t {
  // Use the type.
  return Type.Written->PosEnd();
}

auto spp::asts::FunctionParameterRequiredAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<FunctionParameterRequiredAst>(
    AstClone(Var),
    AstClone(TokColon),
    Type.Written);
  ast->Type = Type.Clone();
  return ast;
}

auto spp::asts::FunctionParameterRequiredAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Var);
  SPP_STRING_APPEND(TokColon).append(" ");
  SPP_STRING_APPEND(Type.Written);
  SPP_STRING_END;
}

SPP_MOD_END
