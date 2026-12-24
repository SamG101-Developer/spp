module;
#include <spp/macros.hpp>

export module spp.analyse.utils.default_values;
import spp.utils.types;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts::meta, struct CompilerMetaData);

/// The default value of a parameter or an attribute, which every
/// call or object initializer leaving it out runs a copy of.
namespace spp::analyse::utils::default_values {
  /// A copy of "written", analysed in "declared_in", the scope
  /// its names are read from. One that declares anything (a
  /// block's scope, a comparison chain's "$cmp") becomes the call
  /// of a closure over it, "(|| written)()": it is run where it
  /// is taken, and what it declares needs a body to belong to.
  SPP_EXP_FUN auto AnalyseDefault(
    ExpressionAst const &written, Scope const &declared_in,
    ScopeManager const &sm, CompilerMetaData &meta) -> Unique<ExpressionAst>;

  /// "leaves" (a "ret", "?" or "gen") would leave the default it
  /// is written in, and so the code running it. One in a closure
  /// written there only leaves the closure.
  SPP_EXP_FUN auto RequireNotInDefault(
    Ast const &leaves, ScopeManager const &sm, CompilerMetaData const &meta) -> void;
}
