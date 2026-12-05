module;
#include <spp/macros.hpp>

export module spp.asts.loop_conditional_expression_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.loop_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LoopConditionalExpressionAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::memory_state, struct LoopEdge);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::LoopConditionalExpressionAst final : LoopExpressionAst {
  SPP_AST_KEY_FUNCTIONS(LoopConditionalExpressionAst);

  /// The loop condition, an expression evaluating to a boolean.
  Unique<ExpressionAst> Cond;

  /// A value of the scope around the loop that ends with it: each
  /// way out of the loop (an "exit", the condition ending it) drops
  /// it, and after the loop it is gone. Never written: an iterable
  /// loop's desugaring names its iterator ("$_iter"), so the borrow
  /// it holds ends with the loop. A "ret" or an "exit" past this
  /// loop drops it with the scope it is declared in.
  Shared<IdentifierAst> EndsWithLoop;

  /// The iterable loop this one was lowered from, which an error
  /// about the loop as a whole points at (this one has no "loop"
  /// written); nullptr for a loop written as one.
  Ast const *LoweredFrom = nullptr;

  /// A loop's condition is reached from 3 different points: the initial entry
  /// from above; a re-iteration from the end of the loop ("BackEdge"); a
  /// re-iteration from a "skip", whose drops the "skip" itself holds.
  /// "BadCond" is when the condition goes false.
  struct {
    Vec<analyse::utils::drop_utils::OwnedValue> Entry, BackEdge;
    Vec<analyse::utils::drop_utils::OwnedValue> CondTemporaries;
    Vec<analyse::utils::drop_utils::OwnedValue> BadCond;
  } _Drops;

  LoopConditionalExpressionAst(
    decltype(TokLoop) &&tok_loop,
    decltype(Cond) &&cond,
    decltype(Body) &&body,
    decltype(ElseBlock) &&else_block);

  ~LoopConditionalExpressionAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  // Todo: Break up and massively tidy
  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  auto InferType(ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

private:
  /// Whether the condition is the literal "true": the loop ends only by
  /// "exit" (or "ret"), and with none it is "!".
  SPP_ATTR_NODISCARD auto _CondIsTrue() const -> bool;

  /// Stage 8's join after the loop: the state after it is the merge
  /// of every path out (the condition ending it, every "exit"), each
  /// path dropping what of a scope around the loop it holds and
  /// another does not; and the loop's own value ("EndsWithLoop")
  /// dropped on every one.
  auto _JoinExits(
    Vec<analyse::utils::memory_state::LoopEdge> const &exits,
    Vec<analyse::scopes::VariableSymbol*> const &outer_syms, bool cond_can_end,
    Vec<analyse::utils::drop_utils::OwnedValue> &&held_at_cond_end, ScopeManager *sm,
    CompilerMetaData *meta) -> void;
};
