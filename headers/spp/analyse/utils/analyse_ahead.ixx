module;
#include <spp/macros.hpp>

export module spp.analyse.utils.analyse_ahead;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct Ast);
use(spp::asts::meta, struct CompilerMetaData);

/// A declaration whose value a comp-time fold can need before stage 7 reaches
/// it, as it may be written below its use or in another module: a "cmp"
/// constant, or a function a fold calls. It is analysed when first needed, and
/// stage 7 finds it done.
namespace spp::analyse::utils::analyse_ahead {
  /// How far the analysis of such a declaration has got.
  SPP_EXP_CLS enum class Progress { kPending, kRunning, kDone };

  /// Run "analyse" for a declaration not analysed yet, in its own scope ("in"),
  /// with none of the reader's metadata. One still running is being read by its
  /// own value, so has none: "site" is raised as non-constant.
  SPP_EXP_FUN auto AnalyseAhead(
    Progress progress, Ast const &site, Opt<Scope&> in, ScopeManager const &sm, CompilerMetaData const &meta,
    FuncRef<void(ScopeManager &, CompilerMetaData &)> analyse) -> void;
}
