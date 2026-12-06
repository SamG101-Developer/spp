module;
#include <spp/macros.hpp>

export module spp.asts.loop_expression_ast;
import spp.analyse.utils.type_join;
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
protected:
  /// The type the loop's "exit"s and its "else" agreed on, at stage 7
  /// ("type_join::TypeJoin"); none for a loop with no "exit".
  Opt<analyse::utils::type_join::JoinedValue> _LoopExitTypeInfo;

  /// "_LoopExitTypeInfo"'s type resolved where it is read ("JoinedValue::TypeScope"), once, at stage 7.
  Shared<TypeRef> _LoopExitRef;

  /// Where the first value given to the loop was written (an
  /// "exit"'s), for an error about the loop's value: the agreed
  /// value may be what the loop is assigned to, which has none.
  Ast const *_FirstExitSite = nullptr;

public:
  /// The "loop" token starting the loop expression.
  Unique<TokenAst> TokLoop;

  /// The body of the loop, executed for each iteration.
  Unique<InnerScopeExpressionAst> Body;

  /// The optional "else" block of the loop, executed when the
  /// condition ends the loop (or the iterable is exhausted),
  /// rather than an "exit".
  Unique<LoopElseStatementAst> ElseBlock;

  LoopExpressionAst(
    decltype(TokLoop) &&tok_loop,
    decltype(Body) &&body,
    decltype(ElseBlock) &&else_block);

  ~LoopExpressionAst() override;

  auto InferType(ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::LoopExpressionAst)
