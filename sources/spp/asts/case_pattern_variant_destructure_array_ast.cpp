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
  const lex::Token tok_l,
  decltype(Elems) &&elems,
  const lex::Token tok_r) :
  CasePatternVariantDestructureAst(
    tok_l.Or(lex::SppTokenType::TK_LEFT_SQUARE_BRACKET), std::move(elems),
    tok_r.Or(lex::SppTokenType::TK_RIGHT_SQUARE_BRACKET)) {
}

spp::asts::CasePatternVariantDestructureArrayAst::~CasePatternVariantDestructureArrayAst() = default;

auto spp::asts::CasePatternVariantDestructureArrayAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL.PosStart();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR.PosEnd();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<CasePatternVariantDestructureArrayAst>(
    TokL,
    AstCloneVec(Elems),
    TokR);
}

auto spp::asts::CasePatternVariantDestructureArrayAst::ToString() const -> Str {
  return _PatternString();
}

auto spp::asts::CasePatternVariantDestructureArrayAst::ConvToVar(
  CompilerMetaData &meta) -> Unique<LocalVariableAst> {
  // The "let" destructure of the same shape, tagged as from a case pattern.
  auto var = MakeUnique<LocalVariableDestructureArrayAst>(TokL, _ElemsToVars(meta), TokR);
  var->MarkFromCasePattern();
  return var;
}

SPP_MOD_END
