module;
#include <spp/macros.hpp>

export module spp.asts.inner_scope_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.site;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common_templated(InnerScopeAst);

/// An inner scope for top level structure implementations
/// (classes, functions, etc.). Bodies of expression asts, such
/// as the "case" or "loop" structures, use the
/// InnerScopeExpressionAst class instead, which supports type
/// inference etc.
SPP_EXP_CLS template <typename T>
struct spp::asts::InnerScopeAst : Ast {
  SPP_AST_KEY_FUNCTIONS_NEVER_PRINTED(InnerScopeAst);

  /// The "{" token that starts the inner scope.
  lex::Token TokL;

  /// The members in the inner scope. They are all the "T"
  /// type or a derived type, so different kinds of asts can
  /// share one inner scope, as long as they derive from a
  /// common base class.
  Vec<T> Members;

  /// The "}" token that ends the inner scope.
  lex::Token TokR;

  static auto NewEmpty() -> Unique<InnerScopeAst>;

  InnerScopeAst(
    lex::Token tok_l,
    decltype(Members) &&members,
    lex::Token tok_r);

  ~InnerScopeAst() override;

  SPP_ATTR_NODISCARD auto FinalMember() const -> Site;

protected:
  InnerScopeAst();
};
