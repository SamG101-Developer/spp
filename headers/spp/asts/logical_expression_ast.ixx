module;
#include <spp/macros.hpp>

export module spp.asts.logical_expression_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LogicalExpressionAst);
use(spp::analyse::utils::body_facts, struct LogicalDrops);
use(spp::analyse::utils::memory_state, struct ScopeSnapshot);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);

/// An "and" or an "or" between two booleans. Unlike the other binary operators
/// ("BinaryExpressionAst") these map to no method: they are control flow, as
/// the right operand runs only where the left does not decide the answer. A
/// chain of comparisons ("a < b < c") is lowered to one.
SPP_EXP_CLS struct spp::asts::LogicalExpressionAst final : ExpressionAst {
  SPP_AST_KEY_FUNCTIONS(LogicalExpressionAst);

  /// The left-hand-side value.
  Unique<ExpressionAst> Lhs;

  /// The "and" or "or" token.
  Unique<TokenAst> TokOp;

  /// The right-hand-side value.
  Unique<ExpressionAst> Rhs;

  /// Whether "op" is one this ast is for: "and" or "or".
  SPP_ATTR_NODISCARD static auto IsLogicalOperator(lex::SppTokenType op) -> bool;

  /// Called by a loop, a guard or a boolean "case" on its condition before
  /// checking it, whose true edge leads into a body. An "and" there keeps what
  /// its right operand's temporaries hold where it answers true, for the body
  /// to read its "is" bindings through, and drops it where the right operand
  /// answers false: after it, they are held exactly where it is true. Anywhere
  /// else they end with the right operand.
  static auto MarkCondition(ExpressionAst const &cond, CompilerMetaData &meta) -> void;

  /// The temporaries held where the condition "cond" answers true, for its
  /// consumer to end on that edge and pass over on the other (none unless it is
  /// an "and" marked a condition).
  SPP_ATTR_NODISCARD static auto HeldWhenTrue(
    ExpressionAst const &cond, CompilerMetaData const &meta) -> Vec<analyse::scopes::VariableSymbol*>;

  LogicalExpressionAst(
    decltype(Lhs) &&lhs,
    decltype(TokOp) &&tok_op,
    decltype(Rhs) &&rhs);

  ~LogicalExpressionAst() override;

  /// Expand a fold (".. and t"), then check both operands are "Bool". The right
  /// operand of an "and" is analysed holding what the left one bound.
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Check both operands, and join the path the right one runs on with the one
  /// it does not.
  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Branch over the right operand where the left one decides the answer.
  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Evaluate the left operand, then the right one if it is reached.
  auto EvaluateCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Always "Bool".
  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Do the substitution of the left and right side operators.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

private:
  /// The temporary a fold's operand is held in (".. and f()" reads each element
  /// off one "f()"), run before the expression.
  Vec<Unique<LetStatementInitializedAst>> _FoldTemps;

  /// Whether this is a fold, as written or expanded.
  SPP_ATTR_NODISCARD auto _IsFold() const -> bool;

  /// Nest a chain of one logical operator to the right ("a and b and c" as
  /// "a and (b and c)").
  auto _NestChainRight() -> void;

  /// Whether the right operand has a scope of its own ("IsOperandScope"): an
  /// "and"'s, where its left operand binds anything, as what that bound holds
  /// there.
  SPP_ATTR_NODISCARD auto _HasRhsScope(CompilerMetaData const &meta) const -> bool;

  /// Run "run" over the right operand. Its scope is entered for it if it has one
  /// ("_HasRhsScope"), declaring there what the left bound where it is true.
  /// Otherwise it runs where the operator stands.
  auto _InRhsScope(ScopeManager &sm, CompilerMetaData const &meta, auto &&run) const -> void;

  /// Declare what an "and"'s left operand bound in its right operand's scope.
  auto _DeclareLhsBound(ScopeManager const &sm, CompilerMetaData const &meta) const -> void;

  /// Stage 8 for a logical operator: join the state the left operand left
  /// with the right operand's, filling "into"'s first two lists.
  auto _JoinShortCircuit(
    ScopeSnapshot const &short_circuit,
    Vec<VariableSymbol*> const &rhs_temporaries, LogicalDrops &into,
    ScopeManager &sm, CompilerMetaData &meta) const -> void;
};
