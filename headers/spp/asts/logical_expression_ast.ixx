module;
#include <spp/macros.hpp>

export module spp.asts.logical_expression_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LogicalExpressionAst);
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

  /// The logic operators ("and", "or") are short-circuiting, meaning the rhs
  /// operands only run on one path. Also track introduced hidden temporaries
  /// introduced on the right-hand-side (e.g. from the "is" expression).
  struct {
    Vec<analyse::utils::drop_utils::OwnedValue> ShortCircuit, AfterRhs;
    Vec<analyse::utils::drop_utils::OwnedValue> RhsTemporaries;
  } _Drops;

  /// Whether "op" is one this ast is for: "and" or "or".
  SPP_ATTR_NODISCARD static auto IsLogicalOperator(lex::SppTokenType op) -> bool;

  /// Called by a loop, a guard or a boolean "case" on its condition before
  /// checking it, whose true edge leads into a body. An "and" there keeps what
  /// its right operand's temporaries hold where it answers true, for the body
  /// to read its "is" bindings through, and drops it where the right operand
  /// answers false: after it, they are held exactly where it is true. Anywhere
  /// else they end with the right operand.
  static auto MarkCondition(ExpressionAst &cond) -> void;

  /// The temporaries held where the condition "cond" answers true, for its
  /// consumer to end on that edge and pass over on the other (none unless it is
  /// an "and" marked a condition).
  SPP_ATTR_NODISCARD static auto HeldWhenTrue(
    ExpressionAst const &cond) -> Vec<analyse::scopes::VariableSymbol*>;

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

  /// Check the left and right side are safe to use in runtime default contexts.
  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

private:
  /// The temporary a fold's operand is held in (".. and f()" reads each element
  /// off one "f()"), run before the expression.
  Vec<Unique<LetStatementInitializedAst>> _FoldTemps;

  /// Whether this has been analysed. A clone has not.
  bool _Analysed = false;

  /// Whether this is a fold, as written or expanded.
  SPP_ATTR_NODISCARD auto _IsFold() const -> bool;

  /// Whether this is a condition ("MarkCondition"), and the right operand's
  /// temporaries it holds on where it answers true: they are dropped only where
  /// it answers false.
  bool _IsCondition = false;
  Vec<VariableSymbol*> _HeldWhenTrue;

  /// Nest a chain of one logical operator to the right ("a and b and c" as
  /// "a and (b and c)").
  auto _NestChainRight() -> void;

  /// An "and"'s right operand's scope, holding what its left operand bound
  /// ("IsOperandScope"), made by Stage 7 when there is any. None otherwise: the
  /// right operand is then walked where the operator stands.
  analyse::scopes::Scope *_RhsScope = nullptr;

  /// Whether "_RhsScope" is the next scope on the walk "sm" makes.
  SPP_ATTR_NODISCARD auto _RhsScopeIsNext(ScopeManager const &sm) const -> bool;

  /// Walk the right operand in its scope ("_RhsScope"), declaring there what
  /// its left operand bound where it is true: "walk" is given the manager to
  /// walk it with. That is "sm", entering the scope, when it is the next on the
  /// walk. Otherwise, the operator is evaluated again out of order (a boolean
  /// "case"'s condition, re-read at compile time in its branch), and a manager
  /// standing at the scope walks it.
  auto _InRhsScope(ScopeManager &sm, auto &&walk) const -> void;

  /// An "and"'s right operand's scope holds what its left operand bound where
  /// it is true: declared on entering it, in every walk.
  auto _DeclareLhsBound(analyse::scopes::Scope &rhs_scope) const -> void;

  /// Stage 8 for a logical operator: join the state the left operand left
  /// with the right operand's, filling the two drop lists above.
  auto _JoinShortCircuit(
    ScopeSnapshot const &short_circuit,
    Vec<VariableSymbol*> const &rhs_temporaries, ScopeManager &sm,
    CompilerMetaData &meta) -> void;
};
