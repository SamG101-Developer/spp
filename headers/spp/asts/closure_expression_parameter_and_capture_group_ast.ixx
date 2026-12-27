module;
#include <spp/macros.hpp>

export module spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ClosureExpressionParameterAndCaptureGroupAst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct FunctionParameterAst);
use(spp::asts, struct FunctionParameterGroupAst);
use(spp::asts, struct ClosureExpressionCaptureGroupAst);
use(spp::asts, struct TokenAst);

namespace spp::asts {
  SPP_EXP_CLS
  using ClosureExpressionParameterGroupAst = FunctionParameterGroupAst;
}

SPP_EXP_CLS struct spp::asts::ClosureExpressionParameterAndCaptureGroupAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(ClosureExpressionParameterAndCaptureGroupAst);

  /// The "|" token that starts the parameter and capture group.
  Unique<TokenAst> TokL;

  /// The parameters passed to the closure when it is called.
  Unique<ClosureExpressionParameterGroupAst> ParamGroup;

  /// The variables captured from the outer scope, which can be
  /// used within the closure's body.
  Unique<ClosureExpressionCaptureGroupAst> CaptureGroup;

  /// The "|" token that ends the parameter and capture group.
  Unique<TokenAst> TokR;

  ClosureExpressionParameterAndCaptureGroupAst(
    decltype(TokL) &&tok_l,
    decltype(ParamGroup) &&param_group,
    decltype(CaptureGroup) &&capture_group,
    decltype(TokR) &&tok_r);

  ~ClosureExpressionParameterAndCaptureGroupAst() override;

  /// Analyse the captures as the arguments they are, in the enclosing body.
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Declare the closure's own parameters and captures, in its outer scope (this
  /// ast's).
  auto AnalyseOwnSymbols(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Check what the captures take from the enclosing body. The closure's own copies of its parameters and
  /// captures are set up by "CheckOwnSymbolsMemory", once the closure's flow
  /// exists.
  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Initialise the closure's own parameters and captures in its flow, and
  /// record the loans its borrowed captures hold in the enclosing body, in
  /// "outer", the scope it is written in. Called after "Stage8_CheckMemory",
  /// inside the closure's "BodyFlow".
  auto CheckOwnSymbolsMemory(Scope &outer, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Bind the closure's parameters (from llvm argument 1) and captures (from its env, "env_ty" at argument 0), in its
  /// outer scope.
  auto CodeGenInClosure(
    llvm::StructType *env_ty, ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void;
};
