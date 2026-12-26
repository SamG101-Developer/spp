module;
#include <spp/macros.hpp>

export module spp.asts.loop_iterable_expression_ast;
import spp.asts.ast_kind;
import spp.asts.loop_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LoopIterableExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct LocalVariableAst);
use(spp::asts, struct LoopConditionalExpressionAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::LoopIterableExpressionAst final : LoopExpressionAst {
  SPP_AST_KEY_FUNCTIONS(LoopIterableExpressionAst);

  /// The iteration variable, filled with each element of the
  /// iterable as the loop iterates.
  Unique<LocalVariableAst> Var;

  /// The "in" keyword, separating the variable from the
  /// iterable being iterated over.
  Unique<TokenAst> TokIn;

  /// The iterable expression to iterate over. This can be any
  /// expression evaluating to a generator type, typically the
  /// ".iter_xxx" family of methods.
  Unique<ExpressionAst> Iterable;

  LoopIterableExpressionAst(
    decltype(TokLoop) &&tok_loop,
    decltype(Var) &&var,
    decltype(TokIn) &&tok_in,
    decltype(Iterable) &&iterable,
    decltype(Body) &&body,
    decltype(ElseBlock) &&else_block);

  ~LoopIterableExpressionAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The type of an iterable loop is the type of the boolean
  /// loop it is desugared into. The base implementation cannot
  /// be used, because the "else" block and every "exit"
  /// statement belong to the transformed loop, not this node.
  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;
};
