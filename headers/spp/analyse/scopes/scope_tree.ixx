module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.instances;
import spp.analyse.utils.default_values;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.sup_attachment;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct ScopeTree);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct Ast);

/// One compilation's scopes: the global scope, the root of the
/// tree, and the lists built while walking it. One per compile,
/// owned by the compiler; every scope manager over it points here
/// ("ScopeManager::Tree"). Destroying it ends the compile: the
/// caches elsewhere that are keyed by its scopes are emptied
/// ("PerCompile"), and then its scopes are freed.
SPP_EXP_CLS struct spp::analyse::scopes::ScopeTree {
  /// Every generic instance made. First, so it is freed last: scopes in the
  /// tree point into the instances' prototypes.
  InstanceStore Instances;

  /// The root of the tree, which records this tree as its own
  /// ("Scope::Tree").
  Shared<Scope> Global;

  /// Each type's non-generic sup blocks, as they are loaded.
  Map<TypeSymbol*, Vec<Scope*>> NormalSupBlocks;

  /// The non-generic sup blocks filed over "sym" ("NormalSupBlocks"), none if there are none. A copy: instantiating
  /// while they are read files more, which moves the map's values.
  SPP_ATTR_NODISCARD auto SupBlocksOf(TypeSymbol const &sym) const -> Vec<Scope*>;

  /// The generic sup blocks ("sup [T] T { ... }"), which apply to
  /// every type they can.
  Vec<Scope*> GnSupBlocks;

  /// Scopes made for things that have no place in the tree of
  /// their own (a closure's type, a generic parameter), held here
  /// for as long as the compile, with the nodes made for them.
  Vec<Unique<asts::Ast>> TempAsts;
  Vec<Unique<Scope>> TempScopes;

  /// The scopes opened directly in a default value's own scope
  /// ("Scope::IsDefaultValue"), by the node that opened each: it is
  /// run by whoever leaves the value out, from where its scopes
  /// cannot be seen.
  Map<std::uint32_t, Scope*> DefaultValueScopes;

  /// The parts of declarations being analysed now, each asked for by the one
  /// before it.
  Vec<utils::on_demand::Running> RunningParts;

  /// The types whose super scopes are being attached now.
  utils::sup_attachment::Matching SupMatching;

  /// The default values being analysed now, each taken by the one before it.
  Vec<utils::default_values::RunningDefault> RunningDefaults;

  /// What a read can have worked out by now, as the stages come to each.
  enum class Stage {
    /// Nothing: names are being declared.
    kDeclaring,
    /// A declaration's part, by whatever reads it first
    /// ("on_demand::TreeToQuery").
    kDeclared,
    /// Super scopes, instances and values too: every "sup" block is filed
    /// ("sup_attachment::StartReading").
    kReading,
    /// As before, but no instance: one made now would never be generated.
    kGenerating,
  };

  Stage Reached = Stage::kDeclaring;

  explicit ScopeTree(Shared<Scope> global);
  ~ScopeTree();

  /// The compile's tree, for a read with no scope or manager in reach; none
  /// between compiles.
  SPP_ATTR_NODISCARD static auto Current() -> Opt<ScopeTree&>;

  ScopeTree(ScopeTree const &) = delete;
  auto operator=(ScopeTree const &) -> ScopeTree& = delete;
};
