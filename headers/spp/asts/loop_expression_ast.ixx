module;
#include <spp/macros.hpp>

export module spp.asts.loop_expression_ast;
import spp.asts.primary_expression_ast;
import spp.utils.types;
import std;

use_common(LoopExpressionAst);
use(spp::asts, struct LoopElseStatementAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::LoopExpressionAst : PrimaryExpressionAst {
  SPP_GCC_VTABLE_FIX
  /// The "loop" token starting the loop expression.
  Unique<TokenAst> TokLoop;

  /// The body of the loop, executed for each iteration.
  Unique<InnerScopeExpressionAst> Body;

  /// The optional "else" block of the loop, executed when the
  /// condition ends the loop (or the iterable is exhausted),
  /// rather than an "exit".
  Unique<LoopElseStatementAst> ElseBlock;

  /// Set when nothing takes this loop's value, as a "case"'s
  /// ("expr_utils::MarkValueDiscarded"): its "exit"s give none.
  bool ValueDiscarded = false;

  LoopExpressionAst(
    decltype(TokLoop) &&tok_loop,
    decltype(Body) &&body,
    decltype(ElseBlock) &&else_block);

  ~LoopExpressionAst() override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::LoopExpressionAst)
