module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.case_pattern_variant_destructure_ast;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.asts.boolean_literal_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.token_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, CasePatternVariantAst);
use_alias(spp::asts, CasePatternVariantDestructureAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CasePatternVariantDestructureAst::CasePatternVariantDestructureAst(
  decltype(TokL) &&tok_l,
  decltype(Elems) &&elems,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Elems(std::move(elems)),
  TokR(std::move(tok_r)) {
}

spp::asts::CasePatternVariantDestructureAst::~CasePatternVariantDestructureAst() = default;

auto spp::asts::CasePatternVariantDestructureAst::_CloneInto(
  CasePatternVariantDestructureAst &clone) const -> void {
  clone._MappedLet = AstClone(_MappedLet);
}

auto spp::asts::CasePatternVariantDestructureAst::_PatternString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Elems, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::CasePatternVariantDestructureAst::_ElemsToVars(
  CompilerMetaData *meta) const -> Vec<Unique<LocalVariableAst>> {
  return Elems
    | genex::views::transform([meta](auto const &x) { return x->ConvToVar(meta); })
    | genex::to<Vec>();
}

auto spp::asts::CasePatternVariantDestructureAst::BindsByMove() const -> bool {
  return genex::any_of(Elems, [](auto const &elem) { return elem->BindsByMove(); });
}

auto spp::asts::CasePatternVariantDestructureAst::_AnalyseDestructure(
  ExpressionAst const *cond, ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Create the new variable from the pattern, in the pattern's scope. A
  // nested object pattern's type is resolved by the "let" it maps to, against
  // the value it takes apart, and by the "case"'s plan for its tests.
  _MappedLet = MakeUnique<LetStatementInitializedAst>(
    nullptr, ConvToVar(meta), nullptr, nullptr, AstClone(cond));
  _MappedLet->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::CasePatternVariantDestructureAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  _AnalyseDestructure(meta->CaseCondition, sm, meta);
}

auto spp::asts::CasePatternVariantDestructureAst::Stage8_CheckMemory(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  _MappedLet->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::CasePatternVariantDestructureAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  const auto _meta_guard = MetaGuard(meta);
  meta->LetStatementPrecomputedValue = meta->LlvmCaseCondition;
  _MappedLet->Stage11_CodeGen(sm, meta, ctx);
  return llvm::ConstantInt::getTrue(*ctx->Context);
}

auto spp::asts::CasePatternVariantDestructureAst::EvaluateCompTime(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  _MappedLet->EvaluateCompTime(sm, meta);
  meta->CompTimeResult = BooleanLiteralAst::True(PosStart());
}

SPP_MOD_END
