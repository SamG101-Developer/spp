module;
#include <spp/macros.hpp>

module spp.analyse.utils.body_facts;

SPP_MOD_BEGIN
auto spp::analyse::utils::body_facts::NodeSet::Mark(
  asts::Ast const &node) -> void {
  _Nodes.insert(node.GetNodeId());
}

auto spp::analyse::utils::body_facts::NodeSet::Has(
  asts::Ast const &node) const -> bool {
  return _Nodes.contains(node.GetNodeId());
}

SPP_MOD_END
