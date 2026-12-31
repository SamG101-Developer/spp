module;
#include <spp/macros.hpp>

module spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.ast;
import spp.utils.ice;
import spp.utils.per_compile;
import spp.utils.ptr;
import spp.utils.types;

namespace spp::analyse::scopes {
  /// What "ScopeTree::Current" gives.
  static ScopeTree *current = nullptr;
}

SPP_MOD_BEGIN
spp::analyse::scopes::ScopeTree::ScopeTree(
  Shared<Scope> global) :
  Global(std::move(global)) {
  Global->OwningTree = this;
  if (current != nullptr) { Ice("a compile was started before the last one ended"); }
  current = this;
}

auto spp::analyse::scopes::ScopeTree::SupBlocksOf(TypeSymbol const &sym) const -> Vec<Scope*> {
  const auto it = NormalSupBlocks.find(const_cast<TypeSymbol*>(&sym));
  return it != NormalSupBlocks.end() ? it->second : Vec<Scope*>();
}

spp::analyse::scopes::ScopeTree::~ScopeTree() {
  // The caches elsewhere hold this compile's scopes, so they are
  // emptied while the scopes are still alive, before the members
  // (the scopes themselves) are freed.
  current = nullptr;
  spp::utils::EmptyPerCompile();
}

auto spp::analyse::scopes::ScopeTree::Current() -> Opt<ScopeTree&> {
  return FromPtr(current);
}

SPP_MOD_END
