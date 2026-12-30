module;
#include <spp/macros.hpp>

export module spp.asts.elements_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.utils.types;
import std;

use_common(ElementsLiteralAst);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct ArrayLiteralExplicitElementsAst);
use(spp::asts, struct ArrayLiteralRepeatedElementAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct TupleLiteralAst);
use(spp::asts, struct TypeAst);

/// The base of the literals made of other expressions: "[a, b]", "[a; n]" and
/// "(a, b)". Each has a type built from its elements' types, or taken from the
/// slot it goes into.
SPP_EXP_CLS struct spp::asts::ElementsLiteralAst : LiteralAst {
  ElementsLiteralAst();
  ~ElementsLiteralAst() override;

  /// The elements as written, in order ("[x; n]" has the one).
  SPP_ATTR_NODISCARD virtual auto Elements() const -> Vec<ExpressionAst*> = 0;

  /// Each element is moved into the literal, in order.
  auto CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The type analysis settled on; for a literal not analysed yet, its type
  /// built as it is.
  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  /// "InferType", resolved where it is read.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Hold a value read back from its identity as "type"
  /// ("comp_generics::SettleValueType").
  auto SettleType(Shared<TypeAst> type) -> void;

  /// The type analysis settled on, null before that.
  SPP_ATTR_NODISCARD auto SettledType() const -> Shared<TypeAst> const&;

protected:
  /// The literal's type, built and analysed once, in analysis. Building it
  /// again for every "InferType" would decide it again in the caller's context.
  Shared<TypeAst> _Type;

  /// Build and analyse the type from the elements.
  virtual auto _BuildType(
    ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst> = 0;

  /// "Arr[elem_type, size]", analysed.
  auto _BuildArrayType(
    TypeAst const &elem_type, Unique<ExpressionAst> size,
    ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst>;

  /// The element type of the array this literal goes into
  /// ("CompilerMetaData::AssignmentTargetType"), or null if it goes into none.
  static auto _ArraySlotType(
    ScopeManager const &sm, CompilerMetaData const &meta) -> Shared<TypeAst>;

  /// The comp-time values of "elems", in order. One that has none raises in its
  /// own evaluation.
  static auto _CompTimeElems(
    Vec<Unique<ExpressionAst>> const &elems, ScopeManager &sm,
    CompilerMetaData &meta) -> Vec<Unique<ExpressionAst>>;
};
