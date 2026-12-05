module;
#include <spp/macros.hpp>

export module spp.asts.literal_ast;
import spp.asts.primary_expression_ast;
import spp.utils.types;
import std;

use_common(LiteralAst);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct ArrayLiteralRepeatedElementAst);
use(spp::asts, struct ArrayLiteralExplicitElementsAst);
use(spp::asts, struct BooleanLiteralAst);
use(spp::asts, struct CharLiteralAst);
use(spp::asts, struct FloatLiteralAst);
use(spp::asts, struct IntegerLiteralAst);
use(spp::asts, struct StringLiteralAst);
use(spp::asts, struct TupleLiteralAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::LiteralAst : PrimaryExpressionAst {
  LiteralAst();
  ~LiteralAst() override;

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

  /// A literal is its own comp-time value: a copy of it. The tuple and array literals evaluate their elements.
  auto EvaluateCompTime(ScopeManager *sm, CompilerMetaData *meta) -> void override;

protected:
  /// The comp-time values of a tuple's or an array's elements, in order. One that has none raises in its own
  /// evaluation.
  static auto _CompTimeElems(
    Vec<Unique<ExpressionAst>> const &elems, ScopeManager *sm, CompilerMetaData *meta) -> Vec<Unique<ExpressionAst>>;
};
