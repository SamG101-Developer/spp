module;
#include <spp/macros.hpp>

export module spp.asts.closure_expression_capture_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ClosureExpressionCaptureGroupAst);
use(spp::asts, struct ClosureExpressionCaptureAst);
use(spp::asts, struct TokenAst);

SPP_EXP_CLS struct spp::asts::ClosureExpressionCaptureGroupAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(ClosureExpressionCaptureGroupAst);

  /// The "caps" token that starts the capture group, showing the
  /// closure has moved on from parameter definitions and is now
  /// capturing variables from the outer scope.
  Unique<TokenAst> TokCaps;

  /// The variables captured from the outer scope, which can be
  /// used within the closure's body.
  Vec<Unique<ClosureExpressionCaptureAst>> Captures;

  static auto NewEmpty() -> Unique<ClosureExpressionCaptureGroupAst>;

  explicit ClosureExpressionCaptureGroupAst(
    decltype(TokCaps) &&tok_caps,
    decltype(Captures) &&captures);

  ~ClosureExpressionCaptureGroupAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Bind each capture to a slot loaded from the closure's env ("env_ty", the function's argument 0) in the current
  /// scope: what the body reads in place of the captured variable.
  auto BindFromEnv(llvm::StructType *env_ty, ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> void;
};
