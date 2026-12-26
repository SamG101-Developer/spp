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
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::memory_state, struct LoopEdge);
use(spp::asts, struct LoopIterableExpressionAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::LoopConditionalExpressionAst final : LoopExpressionAst {
  SPP_AST_KEY_FUNCTIONS(LoopConditionalExpressionAst);

  /// The loop condition, an expression evaluating to a boolean.
  Unique<ExpressionAst> Cond;

  LoopConditionalExpressionAst(
    decltype(TokLoop) &&tok_loop,
    decltype(Cond) &&cond,
    decltype(Body) &&body,
    decltype(ElseBlock) &&else_block);

  ~LoopConditionalExpressionAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  // Todo: Break up and massively tidy
  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

private:
  /// Whether the condition is the literal "true": the loop ends only by
  /// "exit" (or "ret"), and with none it is "!".
  SPP_ATTR_NODISCARD auto _CondIsTrue() const -> bool;

  /// The iterable loop this one is lowered from; none for a loop written as
  /// one.
  SPP_ATTR_NODISCARD auto _IterableSource(CompilerMetaData const &meta) const -> LoopIterableExpressionAst const*;

  /// Stage 8's join after the loop: the state after it is the merge
  /// of every path out (the condition ending it, every "exit"), each
  /// path dropping what of a scope around the loop it holds and
  /// another does not; and an iterable loop's iterator ("$_iter"),
  /// which ends with the loop, dropped on every one. Returns what the path of the condition
  /// ending it drops.
  auto _JoinExits(
    Vec<analyse::utils::memory_state::LoopEdge> const &exits,
    Vec<analyse::scopes::VariableSymbol*> const &outer_syms, bool cond_can_end,
    Vec<analyse::utils::drop_utils::OwnedValue> &&held_at_cond_end, ScopeManager &sm,
    CompilerMetaData &meta) const -> Vec<analyse::utils::drop_utils::OwnedValue>;
};
