module;
#include <spp/macros.hpp>

export module spp.asts.unary_expression_operator_ast;
import spp.asts.ast;
import spp.asts.mixins.type_inferrable_ast;
import spp.utils.types;
import std;

use_common(UnaryExpressionOperatorAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct UnaryExpressionAst);

SPP_EXP_CLS struct spp::asts::UnaryExpressionOperatorAst : Ast, mixins::TypeInferrableAst {
  /// The expression the operator is part of, set as that is built. Null for an
  /// operator on its own, still to be given to one.
  UnaryExpressionAst const *Of = nullptr;

  UnaryExpressionOperatorAst();

  ~UnaryExpressionOperatorAst() override;

  /// The operand the operator applies to: its expression's, null if it is part
  /// of none.
  SPP_ATTR_NODISCARD auto Operand() const -> ExpressionAst*;

  /// Whether the operator builds its own form from its operand as
  /// written ("async" into a closure), which is what the later
  /// stages walk. The expression does not analyse the operand
  /// then, so "Operand" stays as written, and the operator analyses
  /// copies of it.
  SPP_ATTR_NODISCARD virtual auto RebuildsOperand() const -> bool;

  /// Whether the operator walks its operand's later stages itself
  /// (through the call it maps to, or its own form), rather than
  /// the expression walking it first. An operator that rebuilds its
  /// operand always does.
  SPP_ATTR_NODISCARD virtual auto WalksOperand(CompilerMetaData const &meta) const -> bool;

  SPP_ATTR_NODISCARD virtual auto ReadExpr(
    ExprSubst const &sub) const -> Unique<UnaryExpressionOperatorAst>;
};
