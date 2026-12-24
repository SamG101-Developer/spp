module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.default_values;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.asts.ast;
import spp.asts.closure_expression_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
namespace spp::analyse::utils::default_values {
  /// "(|| body)()".
  static auto CallOfClosure(
    Unique<asts::ExpressionAst> &&body) -> Unique<asts::ExpressionAst>;
}

auto spp::analyse::utils::default_values::CallOfClosure(
  Unique<asts::ExpressionAst> &&body) -> Unique<asts::ExpressionAst> {
  using namespace spp::asts;
  const auto bar = [pos = body->PosStart()] {
    return TokenAst::NewEmpty(lex::SppTokenType::TK_VERTICAL_BAR, "|", pos);
  };
  auto params = MakeUnique<FunctionParameterGroupAst>(
    nullptr, Vec<Unique<FunctionParameterAst>>(), nullptr);
  auto closure = MakeUnique<ClosureExpressionAst>(
    nullptr, MakeUnique<ClosureExpressionParameterAndCaptureGroupAst>(bar(), std::move(params), nullptr, bar()),
    nullptr, nullptr, std::move(body));
  return MakeUnique<PostfixExpressionAst>(
    std::move(closure), MakeUnique<PostfixExpressionOperatorFunctionCallAst>(nullptr, nullptr, nullptr));
}

auto spp::analyse::utils::default_values::AnalyseDefault(
  asts::ExpressionAst const &written, scopes::Scope const &declared_in,
  scopes::ScopeManager const &sm, asts::meta::CompilerMetaData &meta) -> Unique<asts::ExpressionAst> {
  const auto _meta_guard = asts::meta::MetaGuard(meta);
  meta.DefaultValueScope = &declared_in;

  // A scope of its own, which shows what it declares. It stands for
  // the scope around it, so it has its ast, but is not one of its
  // children: those are copied into each instantiation.
  auto &own_scope = *sm.Tree().TempScopes.emplace_back(MakeUnique<scopes::Scope>(
    scopes::ScopeBlockName::FromParts("default", {}, written.PosStart()),
    const_cast<scopes::Scope&>(declared_in), FromPtr(declared_in.AstNode)));
  own_scope.IsDefaultValue = true;
  auto tm = sm.NewManagerAt(own_scope);

  auto value = asts::AstDuplicate(written);
  value->Stage7_AnalyseSemantics(tm, meta);
  if (own_scope.Children.empty() and own_scope.LetBindings.empty()) { return value; }

  value = CallOfClosure(asts::AstDuplicate(written));
  value->Stage7_AnalyseSemantics(tm, meta);
  return value;
}

auto spp::analyse::utils::default_values::RequireNotInDefault(
  asts::Ast const &leaves, scopes::ScopeManager const &sm, asts::meta::CompilerMetaData const &meta) -> void {
  using namespace spp::analyse::errors;
  RaiseIf<SppInvalidDefaultValueError>(meta.DefaultValueScope != nullptr, ERR_ARGS(leaves));
}
