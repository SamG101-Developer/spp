module;
#include <spp/macros.hpp>

module spp.asts.literal_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LiteralAst::LiteralAst() = default;
spp::asts::LiteralAst::~LiteralAst() = default;

auto spp::asts::LiteralAst::IsAllowedInDefault() const -> bool {
  // A literal is a value. The array and tuple literals answer
  // for their elements instead, but as a baseline for literals,
  // they can be used as defaults.
  return true;
}

auto spp::asts::LiteralAst::EvaluateCompTime(
  ScopeManager *, CompilerMetaData *meta) -> void {
  meta->CompTimeResult = AstClone(this);
}

auto spp::asts::LiteralAst::_CompTimeElems(
  Vec<Unique<ExpressionAst>> const &elems, ScopeManager *sm, CompilerMetaData *meta) -> Vec<Unique<ExpressionAst>> {
  auto out = Vec<Unique<ExpressionAst>>();
  for (auto const &elem : elems) {
    elem->EvaluateCompTime(sm, meta);
    SPP_ASSERT(meta->CompTimeResult != nullptr);
    out.emplace_back(std::move(meta->CompTimeResult));
  }
  return out;
}

SPP_MOD_END
