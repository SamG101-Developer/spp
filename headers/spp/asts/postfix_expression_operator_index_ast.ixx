module;
#include <spp/macros.hpp>

export module spp.asts.postfix_expression_operator_index_ast;
import spp.asts.ast_kind;
import spp.asts.postfix_expression_operator_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(PostfixExpressionOperatorIndexAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::PostfixExpressionOperatorIndexAst final : PostfixExpressionOperatorAst {
  SPP_AST_KEY_FUNCTIONS(PostfixExpressionOperatorIndexAst);

  /// The "[" token that starts the index expression.
  lex::Token TokL;

  /// The optional "mut" token, making the index mutable.
  lex::Token TokMut;

  /// The expression used to index into the lhs expression.
  Unique<ExpressionAst> Expr;

  /// The "]" token that ends the index expression.
  lex::Token TokR;

  PostfixExpressionOperatorIndexAst(
    lex::Token tok_l,
    lex::Token tok_mut,
    decltype(Expr) &&expr,
    lex::Token tok_r);

  ~PostfixExpressionOperatorIndexAst() override;

  /// The left-hand-side must be "indexable", in the same way
  /// that an iterator-based loop's condition must be
  /// "iterable". Either "IterRef" or "IterMut" must be
  /// superimposed over the left-hand-side, depending on the
  /// presence of the "mut" keyword.
  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
