module;
#include <spp/macros.hpp>

module spp.analyse.utils.body_facts;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.utils.types;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::utils::body_facts, LoweredNode);

SPP_MOD_BEGIN
auto spp::analyse::utils::body_facts::NodeSet::Mark(
  asts::Ast const &node) -> void {
  _Nodes.insert(node.GetNodeId());
}

auto spp::analyse::utils::body_facts::NodeSet::Has(
  asts::Ast const &node) const -> bool {
  return _Nodes.contains(node.GetNodeId());
}

auto spp::analyse::utils::body_facts::BodyFacts::Lower(
  asts::Ast const &node, LoweredNode lowered) -> void {
  if (lowered.Node != nullptr) { MadeFrom.Set(*lowered.Node, &node); }
  Lowered.Set(node, std::move(lowered));
}

auto spp::analyse::utils::body_facts::BodyFacts::SourceOf(
  asts::Ast const &made) const -> Opt<asts::Ast const&> {
  const auto from = MadeFrom.Find(made);
  return from.has_value() ? Opt<asts::Ast const&>(**from) : Nullopt;
}

SPP_MOD_END
