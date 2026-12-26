module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_slice_ast;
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
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorSliceAst::PostfixExpressionOperatorSliceAst(
  Unique<TokenAst> &&tok_l,
  Unique<TokenAst> &&tok_mut,
  Unique<ExpressionAst> &&expr_l_bound,
  Unique<TokenAst> &&tok_to,
  Unique<ExpressionAst> &&expr_r_bound,
  Unique<TokenAst> &&tok_r) :
  TokL(std::move(tok_l)),
  TokMut(std::move(tok_mut)),
  ExprLBound(std::move(expr_l_bound)),
  TokTo(std::move(tok_to)),
  ExprRBound(std::move(expr_r_bound)),
  TokR(std::move(tok_r)) {
}

spp::asts::PostfixExpressionOperatorSliceAst::~PostfixExpressionOperatorSliceAst() = default;

auto spp::asts::PostfixExpressionOperatorSliceAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL->PosStart();
}

auto spp::asts::PostfixExpressionOperatorSliceAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR->PosEnd();
}

auto spp::asts::PostfixExpressionOperatorSliceAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<PostfixExpressionOperatorSliceAst>(
    AstClone(TokL),
    AstClone(TokMut),
    AstClone(ExprLBound),
    AstClone(TokTo),
    AstClone(ExprRBound),
    AstClone(TokR));
}

auto spp::asts::PostfixExpressionOperatorSliceAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("[");
  SPP_STRING_APPEND(TokMut).append(TokMut ? " " : "");
  SPP_STRING_APPEND(ExprLBound).append(ExprLBound ? " " : "");
  SPP_STRING_APPEND_RAW(ExprRBound ? "to " : "to");
  SPP_STRING_APPEND(ExprRBound);
  SPP_STRING_APPEND_RAW("]");
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorSliceAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  operator_desugaring::CheckIndexable(*this, *Lhs, sm, meta);

  // Decide the function variation based upon if the lhs/rhs are nullptr or not.
  const auto prefix = ExprLBound == nullptr and ExprRBound == nullptr
    ? "full"
    : ExprLBound == nullptr
    ? "to"
    : ExprRBound == nullptr
    ? "from"
    : "";

  const auto mut = TokMut != nullptr ? "mut" : "ref";
  const auto func_name = Str("slice_") + mut + (std::strlen(prefix) == 0 ? "" : "_") + prefix;

  // Copies of the bounds written, in order, are the method's arguments.
  auto args = Vec<Unique<ExpressionAst>>();
  if (ExprLBound != nullptr) { args.emplace_back(AstClone(ExprLBound)); }
  if (ExprRBound != nullptr) { args.emplace_back(AstClone(ExprRBound)); }
  meta.Facts->Lowered.Set(*this, {operator_desugaring::MapToMethodCall(
    *this, *Lhs, PosStart(), func_name, std::move(args), sm, meta)});
}

auto spp::asts::PostfixExpressionOperatorSliceAst::ReadExpr(
  ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> {
  // Substitute the inner expressions inside the []
  // tokens. An open-ended slice ("s[to n]", "s[n to]") has
  // no bound on that side, which stays absent.
  // Todo: INLINE:
  const auto read = [&](auto const &bound) {
    return bound != nullptr ? AstClone(bound->ReadExpr(sub)) : nullptr;
  };

  return MakeUnique<PostfixExpressionOperatorSliceAst>(
    AstClone(TokL),
    AstClone(TokMut),
    read(ExprLBound),
    AstClone(TokTo),
    read(ExprRBound),
    AstClone(TokR));
}

SPP_MOD_END
