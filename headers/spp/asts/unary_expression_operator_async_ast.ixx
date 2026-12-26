module;
#include <spp/macros.hpp>

export module spp.asts.unary_expression_operator_async_ast;
import spp.asts.ast_kind;
import spp.asts.unary_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(UnaryExpressionOperatorAsyncAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::utils::async_utils, struct AsyncSpawn);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::UnaryExpressionOperatorAsyncAst final : UnaryExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(UnaryExpressionOperatorAsyncAst);

  /// The "async" keyword, marking the following function call
  /// as called asynchronously.
  Unique<TokenAst> TokAsync;

  explicit UnaryExpressionOperatorAsyncAst(
    decltype(TokAsync) &&tok_async);

  ~UnaryExpressionOperatorAsyncAst() override;

  /// Lower "async f(a, b())" to
  /// "{ let $b = b(); Fut[T]::spawn(|caps a, $b| f(a, $b)) }", or the
  /// spawn alone with nothing to bind.
  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  SPP_ATTR_NODISCARD auto RebuildsOperand() const -> bool override;

private:
  /// Bind the locals, type "call" over them, and build and analyse the spawn
  /// ("AsyncSpawn::Build").
  auto _AnalyseSpawn(
    analyse::utils::async_utils::AsyncSpawn &spawn, Unique<ExpressionAst> &&call,
    ScopeManager &sm, CompilerMetaData &meta) -> Unique<ExpressionAst>;
};
