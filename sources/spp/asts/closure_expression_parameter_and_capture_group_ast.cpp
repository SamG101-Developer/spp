module;
#include <spp/macros.hpp>

module spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_type;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Moves the captures out as call arguments, so the argument
  /// group's analysis can run over them.
  static auto CapturesAsArgs(
    Vec<Unique<ClosureExpressionCaptureAst>> &captures)
    -> Vec<Unique<FunctionCallArgumentAst>>;

  /// Moves the call arguments made by "CapturesAsArgs" back out
  /// as captures.
  static auto ArgsAsCaptures(
    Vec<Unique<FunctionCallArgumentAst>> &args)
    -> Vec<Unique<ClosureExpressionCaptureAst>>;
}

auto spp::asts::CapturesAsArgs(
  Vec<Unique<ClosureExpressionCaptureAst>> &captures)
  -> Vec<Unique<FunctionCallArgumentAst>> {
  //
  return captures
    | genex::views::move
    | genex::views::transform([](auto &&x) { return spp::unique_cast<FunctionCallArgumentAst>(std::move(x)); })
    | genex::to<Vec>();
}

auto spp::asts::ArgsAsCaptures(
  Vec<Unique<FunctionCallArgumentAst>> &args)
  -> Vec<Unique<ClosureExpressionCaptureAst>> {
  //
  return args
    | genex::views::move
    | genex::views::transform([](auto &&x) { return spp::unique_cast<ClosureExpressionCaptureAst>(std::move(x)); })
    | genex::to<Vec>();
}

SPP_MOD_BEGIN
spp::asts::ClosureExpressionParameterAndCaptureGroupAst::ClosureExpressionParameterAndCaptureGroupAst(
  decltype(TokL) &&tok_l,
  decltype(ParamGroup) &&param_group,
  decltype(CaptureGroup) &&capture_group,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  ParamGroup(std::move(param_group)),
  CaptureGroup(std::move(capture_group)),
  TokR(std::move(tok_r)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->CaptureGroup)
}

spp::asts::ClosureExpressionParameterAndCaptureGroupAst::~ClosureExpressionParameterAndCaptureGroupAst() = default;

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::PosStart() const -> std::size_t {
  // Use the opening "|" token.
  return TokL->PosStart();
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::PosEnd() const -> std::size_t {
  // Use the closing "|" token.
  return TokR->PosEnd();
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ClosureExpressionParameterAndCaptureGroupAst>(
    AstClone(TokL),
    AstClone(ParamGroup),
    AstClone(CaptureGroup),
    AstClone(TokR));
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_APPEND(ParamGroup);
  if (not ParamGroup->Params.empty() and CaptureGroup != nullptr and not CaptureGroup->Captures.empty()) {
    SPP_STRING_APPEND_RAW(" ");
  }
  SPP_STRING_APPEND(CaptureGroup);
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Analyse the arguments against the outer scope's symbols
  // (temp move asts).
  auto caps = CapturesAsArgs(CaptureGroup->Captures);

  const auto cap_group = MakeUnique<FunctionCallArgumentGroupAst>(
    nullptr, std::move(caps), nullptr);
  cap_group->Stage7_AnalyseSemantics(sm, meta);

  // New scope for parameters.
  // Todo: The closure scope is parented at the module to
  //  prevent locals leakage. But does this pull in module
  //  constants still? Potentially need to route in the topmost
  //  global scope? Add unit tests.
  auto scope_name = ScopeBlockName::FromParts(
    "closure-outer", {}, PosStart());
  sm->CreateAndMoveIntoNewScope(std::move(scope_name), this);
  CaptureGroup->Captures = ArgsAsCaptures(cap_group->Args);

  // Analyse the parameters and captures. A parameter whose type
  // is "Void" is no parameter, as a function's is not
  // ("FunctionPrototypeAst"): its symbol stays, as the body may
  // name it, but the closure's type and its generated function
  // take no argument for it.
  ParamGroup->Stage7_AnalyseSemantics(sm, meta);
  ParamGroup->RemoveVoidParams(*sm->CurrentScope);
  CaptureGroup->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Analyse the arguments against the outer scope's symbols
  // (temp move asts).
  meta->CurrentLambdaOuterScope = sm->CurrentScope;
  auto caps = CapturesAsArgs(CaptureGroup->Captures);

  const auto cap_group = MakeUnique<FunctionCallArgumentGroupAst>(
    nullptr, std::move(caps), nullptr);
  cap_group->Stage8_CheckMemory(sm, meta);

  // New scope for parameters.
  sm->MoveToNextScope();
  CaptureGroup->Captures = ArgsAsCaptures(cap_group->Args);
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::CheckOwnSymbolsMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Check the parameters and captures.
  ParamGroup->Stage8_CheckMemory(sm, meta);
  CaptureGroup->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::ClosureExpressionParameterAndCaptureGroupAst::CodeGenInClosure(
  llvm::StructType *const env_ty, ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void {
  sm->MoveToNextScope();
  ParamGroup->CodeGenParams(sm, meta, ctx, 1);
  CaptureGroup->BindFromEnv(env_ty, sm, meta, ctx);
}

SPP_MOD_END
