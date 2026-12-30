module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_ast;
import spp.asts.ast;
import spp.asts.mixins.type_inferrable_ast;
import spp.utils.types;
import std;

use_common(PostfixExpressionOperatorAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionAst);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorAst : Ast, mixins::TypeInferrableAst {
  /// The expression the operator is part of, set as that is built. Null for an
  /// operator on its own, still to be given to one.
  PostfixExpressionAst const *Of = nullptr;

  PostfixExpressionOperatorAst();

  ~PostfixExpressionOperatorAst() override;

  /// The left-hand side the operator applies to: its expression's
  /// ("PostfixExpressionAst::Operand"), null if it is part of none.
  SPP_ATTR_NODISCARD auto Lhs() const -> ExpressionAst*;

  /// Whether the operator builds its own form from its operand as
  /// written ("?" into a "case"), which is what the later
  /// stages walk. The expression does not analyse the operand
  /// then, so "Lhs" stays as written, and the operator analyses
  /// copies of it.
  SPP_ATTR_NODISCARD virtual auto RebuildsOperand() const -> bool;

  /// Whether the operator walks its operand's later stages itself
  /// (through the call it maps to, or its own form), rather than
  /// the expression walking it first. An operator that rebuilds its
  /// operand always does.
  SPP_ATTR_NODISCARD virtual auto WalksOperand(CompilerMetaData const &meta) const -> bool;

  /// The name of the frame of the "GenOnce" the operator calls, if it calls
  /// one: what it yields is a place in that frame, not in the receiver.
  SPP_ATTR_NODISCARD virtual auto OnceFrame(CompilerMetaData const &meta) const -> IdentifierAst const*;

  SPP_ATTR_NODISCARD virtual auto ExprParts() const -> Vec<IdentifierAst*>;

  SPP_ATTR_NODISCARD virtual auto ReadExpr(
    ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst>;
};
