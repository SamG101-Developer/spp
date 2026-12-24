module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.symbols;
import spp.asts.ast;
import spp.utils.ice;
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
  opener.SetAstScope(scope);
  return ScopeGuard(*this, scope);
}

auto spp::analyse::scopes::ScopeManager::Enter(
  Ast const &opener) -> ScopeGuard {
  auto *const scope = opener.GetAstScope();
  if (scope == nullptr) { Ice(opener, *CurrentScope, "a scope is entered before it is opened"); }

  // Usually its parent is the current scope. An "and" in a "case"'s condition
  // is evaluated again from inside a branch; a closure's outer scope is
  // re-parented to the module; and one in a default value is run elsewhere.
  auto const *const written_in = scope->LexicalParent != nullptr ? scope->LexicalParent : scope->Parent;
  if (not written_in->IsDefaultValue and not CurrentScope->IsWithin(*written_in)) {
    Ice(opener, *CurrentScope, "a scope is entered from outside where it is written");
  }
  return ScopeGuard(*this, *scope);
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
