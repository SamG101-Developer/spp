module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_tree;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeGuard);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct Ast);
use(spp::utils::errors, class ErrorFormatter);

/// Where an analysis stands in a compile's scope tree. An ast that has a scope
/// opens it once ("Open", which records it on the ast), and every later stage
/// enters it by that ast ("Enter"), in any order and any number of times: a
/// stage with nothing to do in a scope does not enter it.
SPP_EXP_CLS class spp::analyse::scopes::ScopeManager {
  /// The tree this manager stands in: one compile's scopes, shared by every
  /// manager over it.
  ScopeTree *_Tree;

public:
  /// The scope this stands in, which names are looked up from.
  Scope *CurrentScope;

  /// A manager standing at the global scope of "tree".
  explicit ScopeManager(ScopeTree &tree);

  /// The tree this manager stands in.
  SPP_ATTR_NODISCARD auto Tree() const -> ScopeTree&;

  /// The root of that tree.
  SPP_ATTR_NODISCARD auto GlobalScope() const -> Scope*;

  /// Default destructor logic.
  ~ScopeManager();

  /// A new manager standing at "scope" (the global scope by default), to read
  /// or analyse there. This does not enter the scope: its "let"s stay as they
  /// are ("Scope::HideLetBindings").
  SPP_ATTR_NODISCARD auto NewManagerAt(Opt<Scope&> scope) const -> ScopeManager;

  /// Add a scope to the current one, without standing in it or recording it on
  /// an ast: a namespace's, which no one ast opens.
  auto AddScope(
    ScopeName name, Opt<Ast&> ast = Nullopt, Opt<ErrorFormatter&> error_formatter = Nullopt) -> Scope&;

  /// Open "opener"'s scope inside the current one, and stand in it for as long
  /// as the guard lives.
  SPP_ATTR_NODISCARD auto Open(ScopeName name, Ast &opener) -> ScopeGuard;

  /// The scope "opener" opened. A declaration keeps its own; any other node's
  /// is the last it opened in the scope this manager stands in, or in the
  /// nearest one around it. One that is not there is an internal error.
  SPP_ATTR_NODISCARD auto ScopeOf(Ast const &opener) const -> Scope&;

  /// A new manager standing at the scope "opener" opened ("ScopeOf"), to ask
  /// about what is written in it. This does not enter it ("NewManagerAt").
  SPP_ATTR_NODISCARD auto NewManagerIn(Ast const &opener) const -> ScopeManager;

  /// Stand in the scope "opener" opened ("ScopeOf") for as long as the guard
  /// lives.
  SPP_ATTR_NODISCARD auto Enter(Ast const &opener) -> ScopeGuard;
};

/// Standing in a scope. Entering hides its "let" bindings, each declared again
/// where it is written; leaving, an error included, puts them back, and the
/// manager where it stood.
SPP_EXP_CLS class spp::analyse::scopes::ScopeGuard {
  ScopeManager &_Sm;
  Scope &_Entered;
  Scope *_Outer;

public:
  ScopeGuard(ScopeManager &sm, Scope &scope);
  ~ScopeGuard();

  ScopeGuard(ScopeGuard const &) = delete;
  auto operator=(ScopeGuard const &) -> ScopeGuard& = delete;
};
