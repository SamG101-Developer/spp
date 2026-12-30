module;
#include <spp/macros.hpp>

module spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.type_members;
import spp.asts.ast;
import spp.asts.closure_expression_ast;

SPP_MOD_BEGIN
spp::analyse::scopes::ScopeTree::ScopeTree(
  Shared<Scope> global) :
  Global(std::move(global)) {
  Global->OwningTree = this;
}

auto spp::analyse::scopes::ScopeTree::SupBlocksOf(TypeSymbol const &sym) const -> Vec<Scope*> {
  const auto it = NormalSupBlocks.find(const_cast<TypeSymbol*>(&sym));
  return it != NormalSupBlocks.end() ? it->second : Vec<Scope*>();
}

spp::analyse::scopes::ScopeTree::~ScopeTree() {
  // The caches elsewhere hold this compile's scopes, so they are
  // cleared while the scopes are still alive, before the members
  // (the scopes themselves) are freed.
  spp::analyse::utils::monomorphization::StopInstantiatingOnRead();
  spp::analyse::utils::on_demand::StopQueryingOnRead();
  Scope::ClearOpaqueCompValues();
  spp::analyse::scopes::ClearGnParams();
  spp::analyse::utils::sup_attachment::StopAttachingOnRead();
  spp::analyse::utils::type_members::ClearCaches();
  spp::analyse::utils::overload_resolution::ClearCaches();
  spp::analyse::utils::dyn_dispatch::ClearVtables();
  spp::asts::ClosureExpressionAst::ClearMockFnTypes();
}

SPP_MOD_END
