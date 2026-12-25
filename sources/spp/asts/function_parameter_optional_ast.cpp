module;
#include <spp/macros.hpp>

module spp.asts.function_parameter_optional_ast;
import spp.analyse.scopes.scope_manager;
import spp.analyse.utils.common_errors;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.orderable;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::FunctionParameterOptionalAst::FunctionParameterOptionalAst(
  decltype(Var) &&var,
  decltype(TokColon) &&tok_colon,
  Shared<TypeAst> type,
  decltype(TokAssign) &&tok_assign,
  decltype(DefaultVal) &&default_val) :
  FunctionParameterAst(
    std::move(var), std::move(tok_colon), std::move(type),
    utils::OrderableTag::kOptionalParam),
  TokAssign(std::move(tok_assign)),
  DefaultVal(std::move(default_val)) {
}

spp::asts::FunctionParameterOptionalAst::~FunctionParameterOptionalAst() = default;

auto spp::asts::FunctionParameterOptionalAst::PosStart() const -> std::size_t {
  // Use the variable.
  return Var->PosStart();
}

auto spp::asts::FunctionParameterOptionalAst::PosEnd() const -> std::size_t {
  // Use the default value.
  return DefaultVal->PosEnd();
}

auto spp::asts::FunctionParameterOptionalAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<FunctionParameterOptionalAst>(
    AstClone(Var),
    AstClone(TokColon),
    Type.Written,
    AstClone(TokAssign),
    AstClone(DefaultVal));
  ast->Type = Type.Clone();
  return ast;
}

auto spp::asts::FunctionParameterOptionalAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Var);
  SPP_STRING_APPEND(TokColon).append(" ");
  SPP_STRING_APPEND(Type.Written).append(" ");
  SPP_STRING_APPEND(TokAssign).append(" ");
  SPP_STRING_APPEND(DefaultVal);
  SPP_STRING_END;
}

auto spp::asts::FunctionParameterOptionalAst::AnalyseDefault(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  analyse::utils::common_errors::RequirePrimary(*DefaultVal, sm);
  _Default.Analyse(*DefaultVal, Type, sm, meta);
}

auto spp::asts::FunctionParameterOptionalAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the parameter as any other, then its default.
  FunctionParameterAst::Stage8_CheckMemory(sm, meta);
  _Default.CheckMemory(sm, meta);
}

SPP_MOD_END
