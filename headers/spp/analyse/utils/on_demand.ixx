module;
#include <spp/macros.hpp>

export module spp.analyse.utils.on_demand;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, class ScopeTree);
use(spp::analyse::utils::on_demand, class DeclPart);
use(spp::analyse::utils::on_demand, struct Running);
use(spp::asts, struct Ast);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::asts::meta, enum class TypeDepth);

namespace spp::analyse::utils::on_demand {
  /// Let a read with no manager of its own (a symbol's) ask for a declaration's
  /// part, through "tree": from when every name is declared, until the tree
  /// goes.
  SPP_EXP_FUN auto StartQueryingOnRead(scopes::ScopeTree &tree) -> void;
  SPP_EXP_FUN auto StopQueryingOnRead() -> void;

  /// The tree such a read asks through; none before and after.
  SPP_EXP_FUN auto TreeToQuery() -> Opt<scopes::ScopeTree&>;

  /// Thrown by "WaitForReading", for "DeclPart" alone to catch.
  SPP_EXP_CLS struct NotYet {
  };

  /// Whether super scopes can be read ("sup_attachment::StartReading").
  SPP_EXP_FUN auto CanReadSups() -> bool;

  /// Said where a part needs what cannot be read yet (a nested type, a value a
  /// type names): it, and each part that asked for it, are left to be done, to
  /// be asked for again. Only before "CanReadSups".
  SPP_EXP_FUN SPP_ATTR_NORETURN auto WaitForReading() -> void;
}

/// A part of a declaration (a constant's value, a function's body) being
/// analysed now, and where it was asked for: null when a stage's own walk
/// reached it. The compile keeps them in order ("ScopeTree::RunningParts").
SPP_EXP_CLS struct spp::analyse::utils::on_demand::Running {
  DeclPart const *Part;
  asts::Ast const *Site;

  /// Whether it works out no value ("comp_generics::HoldValuesBack"): it alone,
  /// not what it asks for.
  bool HoldsValues = false;
};

/// One part of a declaration, analysed once: when it is first asked for, as it
/// may be written below its use or in another module, or else when a stage's
/// walk reaches it.
SPP_EXP_CLS class spp::analyse::utils::on_demand::DeclPart {
public:
  /// Reached by a walk: run "analyse", unless it is done.
  auto Reach(ScopeManager const &sm, FuncRef<void()> analyse) -> void;

  /// Asked for at "site": run "analyse", unless it is done, in the
  /// declaration's own scope ("in") and to "depth", with none of the reader's
  /// metadata. One still running depends on itself, and one that failed has
  /// nothing to read: either is raised at "site" as non-constant.
  auto Query(
    asts::Ast const &site, Opt<Scope&> in, ScopeManager const &sm, CompilerMetaData const &meta, TypeDepth depth,
    FuncRef<void(ScopeManager &, CompilerMetaData &)> analyse) -> void;

  /// Whether this has been started: a reader that can do without it, as it is
  /// so far, does not ask for one still running.
  SPP_ATTR_NODISCARD auto HasBegun() const -> bool;

  /// Whether it is being analysed now, and whether it has been.
  SPP_ATTR_NODISCARD auto IsRunning() const -> bool;
  SPP_ATTR_NODISCARD auto IsDone() const -> bool;

  /// Whether an error stopped it, which only a recovering compile goes on from.
  SPP_ATTR_NODISCARD auto HasFailed() const -> bool;

  /// Raised at "site" (E3) if it is being worked out now: what is there needs
  /// it whole, so it depends on itself.
  auto RequireNotRunning(asts::Ast const &site, ScopeManager const &sm) const -> void;

  /// Let one that failed be asked for again.
  auto PutOff() -> void;

private:
  enum class Progress { kPending, kRunning, kFailed, kDone } _Progress = Progress::kPending;

  auto _Run(asts::Ast const *site, ScopeManager const &sm, FuncRef<void()> analyse) -> void;
};
