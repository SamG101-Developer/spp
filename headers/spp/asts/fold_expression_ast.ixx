module;
#include <spp/macros.hpp>

export module spp.asts.fold_expression_ast;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(FoldExpressionAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

SPP_EXP_CLS struct spp::asts::FoldExpressionAst final : PrimaryExpressionAst {
  SPP_AST_KEY_FUNCTIONS(FoldExpressionAst);

  /// The ".." fold token that indicates a fold operation. Used
  /// in binary and function call contexts.
  lex::Token TokEllipsis;

  explicit FoldExpressionAst(
    lex::Token tok_ellipsis);

  ~FoldExpressionAst() override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};
