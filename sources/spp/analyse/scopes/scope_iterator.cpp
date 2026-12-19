module;
#include <spp/macros.hpp>

module spp.analyse.scopes.scope_iterator;
import spp.analyse.scopes.scope;
import gch;

SPP_MOD_BEGIN
/// [CHECKED]
spp::analyse::scopes::ScopeIterator::ScopeIterator(
  Opt<Scope&> root) {
  if (root.has_value()) {
    _Stack.emplace_back(ToPtr(root), 0);
  }
}

/// [CHECKED]
spp::analyse::scopes::ScopeIterator::ScopeIterator(ScopeIterator const &other) = default;

spp::analyse::scopes::ScopeIterator::ScopeIterator(ScopeIterator &&other) noexcept = default;

auto spp::analyse::scopes::ScopeIterator::operator=(ScopeIterator const &other) -> ScopeIterator& = default;

auto spp::analyse::scopes::ScopeIterator::operator=(ScopeIterator &&other) noexcept -> ScopeIterator& = default;

spp::analyse::scopes::ScopeIterator::~ScopeIterator() = default;

auto spp::analyse::scopes::ScopeIterator::operator*() -> reference {
  // Hook into the node on the frame at the back of the stack.
  return _Stack.back().Node;
}

/// [CHECKED]
auto spp::analyse::scopes::ScopeIterator::operator++() -> ScopeIterator& {
  // Descend into the next unseen child of the deepest node that has one: this node's first, else (popping each
  // exhausted level) an ancestor's next sibling. An empty stack is the end.
  while (not _Stack.empty()) {
    auto &top = _Stack.back();
    if (top.Seen < top.Node->Children.size()) {
      top.Seen += 1;
      _Stack.emplace_back(top.Node->Children[top.Seen - 1].get(), 0);
      return *this;
    }
    _Stack.pop_back();
  }
  return *this;
}

/// [CHECKED]
auto spp::analyse::scopes::ScopeIterator::operator==(
  ScopeIterator const &other) const -> bool {
  return _Stack.empty() and other._Stack.empty();
}

SPP_MOD_END
