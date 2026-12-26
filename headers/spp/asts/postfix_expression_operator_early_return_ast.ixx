module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_early_return_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorEarlyReturnAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorEarlyReturnAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorEarlyReturnAst);

  /// The "?" token that indicates an early return. The
  /// expression is checked for its result-type failure type,
  /// and if it matches, the error is lifted to the caller.
  Unique<TokenAst> TokQst;

  explicit PostfixExpressionOperatorEarlyReturnAst(
    decltype(TokQst) &&tok_qst);

  ~PostfixExpressionOperatorEarlyReturnAst() override;

  SPP_ATTR_NODISCARD auto RebuildsOperand() const -> bool override;

  /// Lower "f()?" to:
  ///
  ///   {
  ///       let $try = f()
  ///       case $try.op_is_value() { $try.op_as_value() }
  ///       else { ret $try.op_as_residual() }
  ///   }
  ///
  /// In a coroutine, the "ret" is a "gen" of the residual, then a
  /// bare "ret". The operand is read three times, so one that is no
  /// place is evaluated once, into "$try".
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};
