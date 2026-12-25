module;
#include <spp/macros.hpp>

export module spp.asts.utils.comp_value;
import spp.utils.types;
import std;

use(spp::analyse::utils::body_facts, struct BodyFacts);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct ExpressionAst);

namespace spp::asts::utils {
  SPP_EXP_CLS struct CompValue;
}

/// A value known at compile time ("cmp n: USize = 1_uz + 2_uz"): as
/// it was written, and what that comes to. The counterpart of
/// "DeclaredType", for values.
SPP_EXP_CLS struct spp::asts::utils::CompValue {
  /// The value as written: analysed where it is, but never replaced
  /// by its result. Null where there is none.
  Shared<ExpressionAst> Written;

  explicit CompValue(Shared<ExpressionAst> written);

  /// Record what the value comes to: usually the literal it folds
  /// to. Null for one that has no result, which stays as written.
  auto Settle(Shared<ExpressionAst> value) -> void;

  /// Hold the value "Get" gives as analysed in "scope" with "facts",
  /// so that it is not analysed again wherever it is read
  /// ("OperandRefAst").
  auto ShareFrom(Scope &scope, Shared<BodyFacts> facts) -> void;

  /// What the value comes to, or the written one until (or unless)
  /// that is known: one naming a generic has no result.
  SPP_ATTR_NODISCARD auto Get() const -> Shared<ExpressionAst> const&;

  /// A copy of both, sharing neither.
  SPP_ATTR_NODISCARD auto Clone() const -> CompValue;

private:
  Shared<ExpressionAst> _Settled;
};
