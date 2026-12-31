module;
#include <spp/macros.hpp>

export module spp.asts.loop_control_flow_statement_ast;
import spp.asts.ast_kind;
import spp.asts.statement_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LoopControlFlowStatementAst);
use(spp::asts, struct ExitRun);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// The "exit"s of one statement, on one line: how many loops it
/// leaves, and where they start and end.
SPP_EXP_CLS struct spp::asts::ExitRun {
  lex::Token First;
  lex::Token Last;
  std::size_t Count = 0;
};

SPP_EXP_CLS struct spp::asts::LoopControlFlowStatementAst final : StatementAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(LoopControlFlowStatementAst);

  /// The "exit"s, allowing a statement to exit an arbitrary
  /// number of loops. If there are none, the "skip" token will be
  /// present; the parser ensures this.
  ExitRun Exits;

  /// The optional "skip" token, to skip the loop iteration.
  /// Usable with or without "exit" tokens; "exit exit skip"
  /// exits the innermost 2 loops, then skips the iteration of
  /// the 3rd. A "skip" and a value are mutually exclusive, and
  /// the parser prevents both from being present.
  lex::Token TokSkip;

  /// The expression returned to the loop's assignment
  /// variable. For "let x = loop { ... }", "x" can be assigned
  /// a value with the "exit value" statement.
  Unique<ExpressionAst> Expr;

  LoopControlFlowStatementAst(
    ExitRun exits,
    lex::Token tok_skip,
    decltype(Expr) &&expr);

  ~LoopControlFlowStatementAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Whether control leaves this scope here, which an "exit"
  /// or a "skip" always does. Without this, the branch it sits
  /// in reads as falling through, so the memory state it left
  /// behind - values it moved before jumping - is applied to
  /// the code after the "case", which then sees them as moved
  /// on a path that never ran.
  SPP_ATTR_NODISCARD auto Diverges(ScopeManager &sm, CompilerMetaData &meta) -> bool override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

private:
  /// How many loops out the jump goes: one per "exit", and one for the
  /// "skip" (which continues the loop after those the "exit"s leave).
  SPP_ATTR_NODISCARD auto _Jumps() const -> std::size_t;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::LoopControlFlowStatementAst)
