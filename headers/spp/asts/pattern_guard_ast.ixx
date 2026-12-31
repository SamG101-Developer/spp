module;
#include <spp/macros.hpp>

export module spp.asts.pattern_guard_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(PatternGuardAst);
use(spp::asts, struct ExpressionAst);

SPP_EXP_CLS struct spp::asts::PatternGuardAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(PatternGuardAst);

  /// The "and" keyword token, introducing the pattern guard
  /// after a pattern.
  lex::Token TokAnd;

  /// The guard expression, evaluated to determine if the
  /// pattern matches. Must be a boolean expression.
  Unique<ExpressionAst> Expr;

  PatternGuardAst(
    lex::Token tok_and,
    decltype(Expr) &&expression);

  ~PatternGuardAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
