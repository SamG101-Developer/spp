module;
#include <spp/macros.hpp>

export module spp.analyse.utils.default_values;
import spp.analyse.scopes.substitution;
import spp.utils.types;

use_alias(spp::analyse::scopes, GenericSubst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::asts::utils, struct DeclaredType);
use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::utils::default_values, struct DeclaredDefault);
use(spp::analyse::utils::default_values, struct RunningDefault);

/// A default being analysed now, and what it is read with: its own copies are
/// the same only if all of these are. The compile keeps them in order
/// ("ScopeTree::RunningDefaults").
SPP_EXP_CLS struct spp::analyse::utils::default_values::RunningDefault {
  asts::ExpressionAst const *Written;
  scopes::Scope const *DeclaredIn;
  Opt<scopes::GenericSubst> Bindings;

  auto operator==(RunningDefault const &) const -> bool = default;
};

/// The default value of a parameter or an attribute, which every
/// call or object initialiser leaving it out runs a copy of.
namespace spp::analyse::utils::default_values {
  /// A copy of "written", analysed in "declared_in", the scope
  /// its names are read from. One that declares anything (a
  /// block's scope, a comparison chain's "$cmp") becomes the call
  /// of a closure over it, "(|| -> type { written })()": it is run where it
  /// is taken, and what it declares needs a body to belong to.
  /// Read with "bindings", if a call has bound any of its
  /// function's generics. One that takes itself again never ends,
  /// so is refused (E145). "type" is what it is the default of, and
  /// so its target ("[Some(val=1), None]" for an "[Opt[U32]; 2]"),
  /// rather than that of whatever takes it.
  SPP_EXP_FUN auto AnalyseDefault(
    ExpressionAst const &written, Shared<TypeAst> const &type, Scope const &declared_in,
    ScopeManager const &sm, CompilerMetaData &meta,
    Opt<GenericSubst> const &bindings = Nullopt) -> Unique<ExpressionAst>;

  /// "leaves" (a "ret", "?" or "gen") would leave the default it
  /// is written in, and so the code running it. One in a closure
  /// written there only leaves the closure.
  SPP_EXP_FUN auto RequireNotInDefault(
    Ast const &leaves, ScopeManager const &sm, CompilerMetaData const &meta) -> void;
}

/// The copy of a default that is checked where it is declared. It is never run,
/// so its facts are its own; a call or an object taking the default analyses a
/// copy as part of the body it is in ("AnalyseDefault").
SPP_EXP_CLS struct spp::analyse::utils::default_values::DeclaredDefault {
  DeclaredDefault();
  ~DeclaredDefault();

  /// Analyse "written" in the current scope, and require it to be of "type".
  auto Analyse(
    ExpressionAst const &written, DeclaredType const &type,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Check its memory, where it has been analysed.
  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) const -> void;

private:
  Unique<ExpressionAst> _Value;
  Unique<BodyFacts> _Facts;
};
