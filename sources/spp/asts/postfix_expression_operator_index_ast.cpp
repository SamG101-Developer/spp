module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_index_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_compare;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorIndexAst::PostfixExpressionOperatorIndexAst(
  Unique<TokenAst> &&tok_l,
  Unique<TokenAst> &&tok_mut,
  Unique<ExpressionAst> &&expr,
  Unique<TokenAst> &&tok_r) :
  TokL(std::move(tok_l)),
  TokMut(std::move(tok_mut)),
  Expr(std::move(expr)),
  TokR(std::move(tok_r)) {
}

spp::asts::PostfixExpressionOperatorIndexAst::~PostfixExpressionOperatorIndexAst() = default;

auto spp::asts::PostfixExpressionOperatorIndexAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL->PosStart();
}

auto spp::asts::PostfixExpressionOperatorIndexAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR->PosEnd();
}

auto spp::asts::PostfixExpressionOperatorIndexAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<PostfixExpressionOperatorIndexAst>(
    AstClone(TokL),
    AstClone(TokMut),
    AstClone(Expr),
    AstClone(TokR));
}

auto spp::asts::PostfixExpressionOperatorIndexAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("[");
  SPP_STRING_APPEND(TokMut).append(TokMut ? " " : "");
  SPP_STRING_APPEND(Expr);
  SPP_STRING_APPEND_RAW("]");
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorIndexAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // "a[i]" is "a.index_ref(i)", or "a.index_mut(i)" for "a[mut i]", over a copy: this stays as written.
  operator_desugaring::CheckIndexable(*this, *Lhs, sm, meta);
  auto args = Vec<Unique<ExpressionAst>>();
  args.emplace_back(AstClone(Expr));
  meta.Facts->Lowered.Set(*this, {operator_desugaring::MapToMethodCall(
    *this, *Lhs, PosStart(), TokMut != nullptr ? "index_mut" : "index_ref", std::move(args), sm, meta)});
}

auto spp::asts::PostfixExpressionOperatorIndexAst::ReadExpr(
  analyse::scopes::ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> {
  // Substitute the inner expression inside the []
  // tokens.
  return MakeUnique<PostfixExpressionOperatorIndexAst>(
    AstClone(TokL),
    AstClone(TokMut),
    AstClone(Expr->ReadExpr(sub)),
    AstClone(TokR));
}

SPP_MOD_END
