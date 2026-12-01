module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.case_pattern_variant_destructure_array_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_array_ast;
import spp.asts.token_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CasePatternVariantDestructureArrayAst::CasePatternVariantDestructureArrayAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  CasePatternVariantDestructureAst(std::move(tok_l), std::move(elems), std::move(tok_r)) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokL, lex::SppTokenType::TK_LEFT_SQUARE_BRACKET, "[");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->TokR, lex::SppTokenType::TK_RIGHT_SQUARE_BRACKET, "]");
}

spp::asts::CasePatternVariantDestructureArrayAst::~CasePatternVariantDestructureArrayAst() = default;

auto spp::asts::CasePatternVariantDestructureArrayAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL->PosStart();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR->PosEnd();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto c = MakeUnique<CasePatternVariantDestructureArrayAst>(
    AstClone(TokL),
    AstCloneVec(Elems),
    AstClone(TokR));
  _CloneInto(*c);
  return c;
}

auto spp::asts::CasePatternVariantDestructureArrayAst::ToString() const -> Str {
  return _PatternString();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::ConvToVar(
  CompilerMetaData *meta) -> Unique<LocalVariableAst> {
  // The "let" destructure of the same shape, tagged as from a case pattern.
  auto var = MakeUnique<LocalVariableDestructureArrayAst>(AstClone(TokL), _ElemsToVars(meta), AstClone(TokR));
  var->MarkFromCasePattern();
  return var;
}

SPP_MOD_END
