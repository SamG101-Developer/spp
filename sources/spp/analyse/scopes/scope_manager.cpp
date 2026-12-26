module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.symbols;
import spp.asts.ast;
import spp.utils.ice;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, Ast);
use_alias(spp::utils::errors, ErrorFormatter);

SPP_MOD_BEGIN
spp::analyse::scopes::ScopeManager::ScopeManager(
  ScopeTree &tree) :
  _Tree(&tree),
  CurrentScope(tree.Global.get()) {
}

spp::analyse::scopes::ScopeManager::~ScopeManager() = default;

auto spp::analyse::scopes::ScopeManager::Tree() const -> ScopeTree& {
  return *_Tree;
}

auto spp::analyse::scopes::ScopeManager::GlobalScope() const -> Scope* {
  return _Tree->Global.get();
}

auto spp::analyse::scopes::ScopeManager::NewManagerAt(
  Opt<Scope&> scope) const -> ScopeManager {
  auto out = ScopeManager(*_Tree);
  if (scope.has_value()) { out.CurrentScope = ToPtr(scope); }
  return out;
}

auto spp::analyse::scopes::ScopeManager::AddScope(
  ScopeName name, Opt<Ast&> ast, Opt<ErrorFormatter&> error_formatter) -> Scope& {
  return *CurrentScope->Children.emplace_back(
    MakeUnique<Scope>(std::move(name), *CurrentScope, ast, error_formatter));
}

auto spp::analyse::scopes::ScopeManager::Open(
  ScopeName name, Ast &opener) -> ScopeGuard {
  auto &scope = AddScope(std::move(name), opener);
  scope.OpenedBy = opener.GetNodeId();
  if (CurrentScope->IsDefaultValue) { _Tree->DefaultValueScopes.insert_or_assign(scope.OpenedBy, &scope); }
  opener.SetAstScope(scope);
  return ScopeGuard(*this, scope);
}

auto spp::analyse::scopes::ScopeManager::ScopeOf(
  Ast const &opener) const -> Scope& {
  if (auto *const own = opener.GetAstScope(); own != nullptr) { return *own; }

  // Usually it is in the current scope. An "and" in a "case"'s condition is
  // evaluated again from inside a branch, so the scopes around it are looked in
  // too, as written: a closure's outer scope is re-parented to the module.
  const auto id = opener.GetNodeId();
  for (auto const *at = CurrentScope; at != nullptr;
    at = at->LexicalParent != nullptr ? at->LexicalParent : at->Parent) {
    for (auto const &child : at->Children | genex::views::reverse) {
      if (child->OpenedBy == id) { return *child; }
    }
  }
  const auto it = _Tree->DefaultValueScopes.find(id);
  if (it == _Tree->DefaultValueScopes.end()) {
    Ice(opener, *CurrentScope, "a scope is asked for before it is opened, or from outside where it is written");
  }
  return *it->second;
}

auto spp::analyse::scopes::ScopeManager::NewManagerIn(
  Ast const &opener) const -> ScopeManager {
  return NewManagerAt(ScopeOf(opener));
}

auto spp::analyse::scopes::ScopeManager::Enter(
  Ast const &opener) -> ScopeGuard {
  return ScopeGuard(*this, ScopeOf(opener));
}

spp::analyse::scopes::ScopeGuard::ScopeGuard(
  ScopeManager &sm, Scope &scope) :
  _Sm(sm),
  _Entered(scope),
  _Outer(sm.CurrentScope) {
  _Sm.CurrentScope = &_Entered;
  _Entered.HideLetBindings();
}

spp::analyse::scopes::ScopeGuard::~ScopeGuard() {
  // Back to where the manager stood, not to the parent, which is the module
  // for a closure's outer scope.
  _Entered.RevealLetBindings();
  _Sm.CurrentScope = _Outer;
}

SPP_MOD_END
