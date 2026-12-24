module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.function_parameter_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.order_utils;
import spp.analyse.utils.type_predicates;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_optional_ast;
import spp.asts.function_parameter_required_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_type;
import spp.utils.ice;
import spp.utils.types;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::FunctionParameterGroupAst::FunctionParameterGroupAst(
  decltype(TokL) &&tok_l,
  decltype(Params) &&params,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Params(std::move(params)),
  TokR(std::move(tok_r)) {
}

spp::asts::FunctionParameterGroupAst::~FunctionParameterGroupAst() = default;

auto spp::asts::FunctionParameterGroupAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL != nullptr ? TokL->PosStart() : Params.empty() ? 0 : Params.front()->PosStart();
}

auto spp::asts::FunctionParameterGroupAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR != nullptr ? TokR->PosEnd() : Params.empty() ? 0 : Params.back()->PosEnd();
}

auto spp::asts::FunctionParameterGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<FunctionParameterGroupAst>(
    AstClone(TokL),
    AstCloneVec(Params),
    AstClone(TokR));
}

auto spp::asts::FunctionParameterGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Params, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::FunctionParameterGroupAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Create sets of parameters based on conditions.
  const auto self_params = Params
    | genex::views::ptr
    | genex::views::cast_dynamic<FunctionParameterSelfAst*>
    | genex::to<Vec>();

  const auto variadic_params = Params
    | genex::views::ptr
    | genex::views::cast_dynamic<FunctionParameterVariadicAst*>
    | genex::to<Vec>();

  const auto param_names = Params
    | genex::views::transform([](auto const &x) { return x->ExtractNames(); })
    | genex::views::join
    | genex::to<Vec>()
    | genex::views::duplicates({}, genex::meta::deref)
    | genex::to<Vec>();

  const auto unordered_params = order_utils::DoOrderParams(Params
    | genex::views::ptr
    | genex::views::cast_dynamic<mixins::OrderableAst*>
    | genex::to<Vec>());

  // Check there is only 1 "self" parameter.
  RaiseIf<SppMultipleSelfParametersError>(
    self_params.size() > 1,
    ERR_ARGS(*self_params[0], *self_params[1]));

  // Check there is only 1 variadic parameter, and it is last.
  RaiseIf<SppMultipleVariadicParametersError>(
    variadic_params.size() > 1,
    ERR_ARGS(*variadic_params[0], *variadic_params[1]));

  // Check there are no duplicate parameter names.
  RaiseIf<SppIdentifierDuplicateError>(
    not param_names.empty(),
    ERR_ARGS(*param_names[0], *param_names[1], "keyword function-argument"));

  // Check the parameters are in the correct order.
  RaiseIf<SppOrderInvalidError>(
    not unordered_params.empty(),
    ERR_ARGS(
      unordered_params[1].first, *unordered_params[1].second,
      unordered_params[0].first, *unordered_params[0].second));

  // Analyse the parameters.
  for (auto const &param : Params) { param->Stage7_AnalyseSemantics(sm, meta); }
}

auto spp::asts::FunctionParameterGroupAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check each parameter's memory.
  for (auto const &param : Params) { param->Stage8_CheckMemory(sm, meta); }
}

auto spp::asts::FunctionParameterGroupAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  CodeGenParams(sm, meta, ctx, 0);
  return nullptr;
}

auto spp::asts::FunctionParameterGroupAst::CodeGenParams(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx, const unsigned first_arg) -> void {
  const auto llvm_fn = ctx.Builder.GetInsertBlock()->getParent();
  auto arg_index = first_arg;
  for (auto const &param : Params) {
    SPP_ASSERT(arg_index < llvm_fn->arg_size());
    // The parameter's binding holds its argument: the value is external, so there is nothing to generate for it.
    param->Var->Stage11_CodeGen(
      sm, meta, ctx, LocalInit{.Precomputed = llvm_fn->getArg(arg_index)});
    ++arg_index;
  }

  // A stripped "Void" parameter ("RemoveVoidParams") has no argument: its binding holds the one "Void" value, so it
  // has a slot like any other parameter (an intrinsic reads one by its slot).
  for (auto const &param : _VoidParams) {
    param->Var->Stage11_CodeGen(sm, meta, ctx, LocalInit{.Precomputed = codegen::VoidStructValue(ctx)});
  }
}

auto spp::asts::FunctionParameterGroupAst::GetAllParams() const -> Vec<FunctionParameterAst*> {
  // Filter by casting.
  auto out = Vec<FunctionParameterAst*>();
  for (auto const &param : Params) { out.push_back(param.get()); }
  return out;
}

auto spp::asts::FunctionParameterGroupAst::GetSelfParam() const -> FunctionParameterSelfAst* {
  // The first (and only) "self" parameter.
  for (auto const &param : Params) {
    if (auto *self_param = param->To<FunctionParameterSelfAst>()) { return self_param; }
  }
  return nullptr;
}

auto spp::asts::FunctionParameterGroupAst::GetOptionalParams() const -> Vec<FunctionParameterOptionalAst*> {
  // Filter by casting.
  auto out = Vec<FunctionParameterOptionalAst*>();
  for (auto const &param : Params) {
    if (auto *opt_param = param->To<FunctionParameterOptionalAst>()) { out.push_back(opt_param); }
  }
  return out;
}

auto spp::asts::FunctionParameterGroupAst::GetVariadicParam() const -> FunctionParameterVariadicAst* {
  // The first (and only) variadic parameter.
  for (auto const &param : Params) {
    if (auto *var_param = param->To<FunctionParameterVariadicAst>()) { return var_param; }
  }
  return nullptr;
}

auto spp::asts::FunctionParameterGroupAst::IsVoidParam(
  FunctionParameterAst const &param, Scope const &scope) -> bool {
  IMPORT_UTILS;
  // Only a "Void" taken by value is no parameter: a borrow of one
  // ("&Void", "&mut Void", a "&self" of "Void") is a pointer like
  // any other borrow. "self" keeps its convention apart.
  if (const auto self = param.To<FunctionParameterSelfAst>(); self != nullptr and self->Conv != nullptr) { return false; }
  return param.Type.Get()->GetConvention() == nullptr
    and type_predicates::IsTypeVoid(TypeRef::ForKindCheck(*param.Type.Get(), scope), scope);
}

auto spp::asts::FunctionParameterGroupAst::RemoveVoidParams(
  Scope const &scope) -> void {
  // Strip any parameter that is the Void type, using the other
  // helper. The stripped ones are kept, in the declared order.
  if (_Declared.empty()) { _Declared = GetAllParams(); }
  auto kept = Vec<Unique<FunctionParameterAst>>();
  for (auto &param : Params) {
    (IsVoidParam(*param, scope) ? _VoidParams : kept).emplace_back(std::move(param));
  }
  Params = std::move(kept);
}

auto spp::asts::FunctionParameterGroupAst::GetDeclaredParams() const -> Vec<FunctionParameterAst*> {
  return _Declared.empty() ? GetAllParams() : _Declared;
}

auto spp::asts::FunctionParameterGroupAst::GetDeclaredNonSelfParams() const -> Vec<FunctionParameterAst*> {
  return GetDeclaredParams()
    | genex::views::filter([](auto const *param) { return param->template To<FunctionParameterSelfAst>() == nullptr; })
    | genex::to<Vec>();
}

auto spp::asts::FunctionParameterGroupAst::GetNonSelfParams() const -> Vec<FunctionParameterAst*> {
  // Filter by casting.
  auto out = Vec<FunctionParameterAst*>();
  for (auto const &param : Params) {
    if (param->To<FunctionParameterSelfAst>() == nullptr) { out.push_back(param.get()); }
  }
  return out;
}

SPP_MOD_END
