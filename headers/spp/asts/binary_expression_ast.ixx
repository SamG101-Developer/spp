module;
#include <spp/macros.hpp>

export module spp.asts.binary_expression_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(BinaryExpressionAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LogicalExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// A binary expression between 2 operators, either a normal
/// "+", "*" etc, or a compound assignment operator like "+=".
/// These all map to their method like ".add". Also handles
/// comparison chain collapsing, like Python, and binary
/// folding. Note "is" has its own expression ast, and so do
/// "and" and "or" ("LogicalExpressionAst").
SPP_EXP_CLS struct spp::asts::BinaryExpressionAst final : ExpressionAst {
  SPP_AST_KEY_FUNCTIONS(BinaryExpressionAst);

  /// The left-hand-side value.
  Unique<ExpressionAst> Lhs;

  /// The binary operation token.
  Unique<TokenAst> TokOp;

  /// The right-hand-side value.
  Unique<ExpressionAst> Rhs;

  BinaryExpressionAst(
    decltype(Lhs) &&lhs,
    decltype(TokOp) &&tok_op,
    decltype(Rhs) &&rhs);

  ~BinaryExpressionAst() override;

  /// Handle the conversion of a binary expression into a method, collapse
  /// comparison chains, and handle binary folding like "a + .." for tuples.
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Run the memory check through what this was lowered to.
  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The type of what this was lowered to; before then, what it will be.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Do the substitution of the left and right side operators.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

private:
  /// An open pack's fold of three elements is only the type of every fold of
  /// three or more if the fold of two has it too: each element more is then the
  /// same step again.
  auto _CheckOpenPackFold(
    IdentifierAst const &pack, bool from_left, ScopeManager &sm, CompilerMetaData &meta) -> void;
};
