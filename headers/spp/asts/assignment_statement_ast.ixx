module;
#include <spp/macros.hpp>

export module spp.asts.assignment_statement_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.statement_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(AssignmentStatementAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TokenAst);

/// An assignment statement allows for one or more values to be assigned inline.
/// Compound assignment expressions are binary expressions; assignment is
/// restricted and Void returning (a statement). Supports "a, b = b, a".
SPP_EXP_CLS struct spp::asts::AssignmentStatementAst final : StatementAst {
  SPP_AST_KEY_FUNCTIONS(AssignmentStatementAst);

  /// The targets written on the left-hand-side: variables, fields, or what a
  /// borrow points at ("x@").
  Vec<Unique<ExpressionAst>> Lhs;

  /// The "=" token.
  Unique<TokenAst> TokAssign;

  /// The values on the right-hand-side.
  Vec<Unique<ExpressionAst>> Rhs;

  /// An assignment can overwrite an owned value currently stored, so track it
  /// for "drop" injection. Nullopt per slot where no overwrite takes place.
  struct {
    Vec<Opt<analyse::utils::drop_utils::OwnedValue>> Overwrite;
  } _Drops;

  AssignmentStatementAst(
    decltype(Lhs) &&lhs,
    decltype(TokAssign) &&tok_assign,
    decltype(Rhs) &&rhs);

  ~AssignmentStatementAst() override;

  /// Each target must be a place: an identifier, a runtime field access, or a
  /// deref of a borrow. Checks the counts match, each value is assignable to
  /// its target, and the target may be written (mutability and borrows).
  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Perform all the initialisation/moving checks, and possible partial move
  /// resolutions too.
  auto Stage8_CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Run the codegen steps to convert the right-side values and inject them
  /// into the left-side symbols. All the right-side values are evaluated first,
  /// allowing "a, b = b, a" to evaluate.
  auto Stage11_CodeGen(
    ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::Value* override;

  /// As long as all the right-hand-side values are compile-time evaluatable,
  /// move the resolved right-side values into the left-side symbols.
  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

private:
  /// Whether target "i" drops the value it held before the store.
  SPP_ATTR_NODISCARD auto _DropsOldAt(std::size_t i) const -> bool;

  /// Bind target "i" (and its type) into the meta data, for the value
  /// assigned to it to read.
  auto _BindTarget(
    std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// Raise if target "i" is an attribute or a deref that may not be written:
  /// neither "mut" nor mutably borrowed.
  auto _CheckTargetWritable(
    std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// Check the memory of value "i", moving it and handling the loans its
  /// target holds. Run for every value before any target is checked.
  auto _CheckValueMemory(
    std::size_t i, ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// Check that target "i" can be written over, recording the drop of what it
  /// held, and mark it initialised.
  auto _CheckTargetMemory(
    std::size_t i, ScopeManager &sm, CompilerMetaData &meta) -> void;
};
