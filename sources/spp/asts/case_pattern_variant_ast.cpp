module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.case_pattern_variant_ast;
import spp.analyse.utils.body_facts;
import spp.asts.local_variable_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, CasePatternVariantAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CasePatternVariantAst::CasePatternVariantAst() = default;

spp::asts::CasePatternVariantAst::~CasePatternVariantAst() = default;

auto spp::asts::CasePatternVariantAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // A pattern that is lowered to nothing (a literal) is tested by
  // the "case"'s plan, whose result stands.
  if (meta.Facts->Lowered.Find(*this)) { Ast::EvaluateCompTime(sm, meta); }
}

auto spp::asts::CasePatternVariantAst::BindsByMove() const -> bool {
  // Only the patterns that name something take anything;
  // every other kind is a test.
  return false;
}

auto spp::asts::CasePatternVariantAst::ConvToVar(
  CompilerMetaData &) -> Unique<LocalVariableAst> {
  // Default implementation for case pattern variants
  // that do not create variables.
  return nullptr;
}

SPP_MOD_END
