module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.function_parameter_optional_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.type_compare;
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
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::FunctionParameterOptionalAst::FunctionParameterOptionalAst(
  decltype(Var) &&var,
  decltype(TokColon) &&tok_colon,
  decltype(Type) type,
  decltype(TokAssign) &&tok_assign,
  decltype(DefaultVal) &&default_val) :
  FunctionParameterAst(
    std::move(var), std::move(tok_colon), std::move(type),
    utils::OrderableTag::kOptionalParam),
  TokAssign(std::move(tok_assign)),
  DefaultVal(std::move(default_val)) {
  Source.OriginalDefaultVal = AstClone(DefaultVal);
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
    AstCloneShared(Type),
    AstClone(TokAssign),
    AstClone(DefaultVal));
  ast->Source.OriginalDefaultVal = AstClone(Source.OriginalDefaultVal);
  return ast;
}

auto spp::asts::FunctionParameterOptionalAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Var);
  SPP_STRING_APPEND(TokColon).append(" ");
  SPP_STRING_APPEND(Type).append(" ");
  SPP_STRING_APPEND(TokAssign).append(" ");
  SPP_STRING_APPEND(DefaultVal);
  SPP_STRING_END;
}

auto spp::asts::FunctionParameterOptionalAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Perform default analysis steps.
  if (_DefaultAnalysed) { return; }
  FunctionParameterAst::Stage7_AnalyseSemantics(sm, meta);

  // What a default may hold is limited, because it is
  // copied into every call that leaves it out. Ensure
  // it is valid.
  auto const &written = Source.OriginalDefaultVal != nullptr
    ? *Source.OriginalDefaultVal
    : *DefaultVal;

  RaiseIf<SppInvalidDefaultValueError>(
    not written.IsAllowedInDefault(),
    ERR_ARGS(written, "parameter", "call"));

  // Standard ast shape check on what's valid as a primary
  // expression.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ParameterDefaultScope = sm.CurrentScope;
    DefaultVal->Stage7_AnalyseSemantics(sm, meta);
  }
  common_errors::RequirePrimary(*DefaultVal, sm);

  // Do a type check on the default value's type vs the type
  // given; the default's type is only spelled out for the
  // error.
  if (not type_compare::Assignable(
    TypeRef::Of(*Type, *sm.CurrentScope), DefaultVal->InferTypeRef(sm, meta),
    *sm.CurrentScope, *sm.CurrentScope)) {
    const auto default_type = DefaultVal->InferType(sm, meta);
    Raise<SppTypeMismatchError>(ERR_ARGS(*Source.OriginalType, *Type, *DefaultVal, *default_type));
  }
  _DefaultAnalysed = true;
}

auto spp::asts::FunctionParameterOptionalAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Perform default memory checking steps.
  IMPORT_UTILS;
  FunctionParameterAst::Stage8_CheckMemory(sm, meta);

  // Check the memory status of the default value expression. It is never run here, only copied into each call that
  // leaves it out, which makes its "GenOnce" frames ("CompilerMetaData::ParameterDefaultScope").
  const auto _meta_guard = MetaGuard(meta);
  meta.ParameterDefaultScope = sm.CurrentScope;
  DefaultVal->Stage8_CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(
    *DefaultVal, *DefaultVal, sm, meta);
}

SPP_MOD_END
