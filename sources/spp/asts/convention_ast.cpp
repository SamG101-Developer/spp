module;
#include <spp/macros.hpp>

module spp.asts.convention_ast;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ConventionAst::ConventionAst(
  const ConventionTag tag) :
  _Tag(tag) {
}

spp::asts::ConventionAst::~ConventionAst() = default;

auto spp::asts::ConventionAst::operator==(
  Opt<ConventionAst const&> that) const -> bool {
  // Equality is based on the tag.
  return _Tag == (that.has_value() ? that->_Tag : ConventionTag::MOV);
}

auto spp::asts::ConventionAst::operator==(
  const ConventionTag that_tag) const -> bool {
  // Match the internal tag.
  return _Tag == that_tag;
}

auto spp::asts::ConvRank(Opt<ConventionAst const&> conv) -> std::uint8_t {
  return not conv.has_value() ? 2 : *conv == ConventionTag::MUT ? 1 : 0;
}

SPP_MOD_END
