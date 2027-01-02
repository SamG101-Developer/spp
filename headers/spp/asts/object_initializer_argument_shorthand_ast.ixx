module;
#include <spp/macros.hpp>

export module spp.asts.object_initializer_argument_shorthand_ast;
import spp.asts.ast_kind;
import spp.asts.object_initializer_argument_ast;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(ObjectInitializerArgumentShorthandAst);
use(spp::asts, struct ExpressionAst);

/// A shorthand argument in an object initializer. It forces
/// the argument to be matched by shorthand value rather than
/// a keyword.
SPP_EXP_CLS struct spp::asts::ObjectInitializerArgumentShorthandAst final : ObjectInitializerArgumentAst {
  SPP_AST_KEY_FUNCTIONS(ObjectInitializerArgumentShorthandAst);

  /// The optional ".." token indicating an "else" argument.
  /// This fills all the missing attributes in the object with
  /// the corresponding attributes from this argument.
  lex::Token TokEllipsis;

  explicit ObjectInitializerArgumentShorthandAst(
    lex::Token tok_ellipsis,
    decltype(Val) &&val);

  ~ObjectInitializerArgumentShorthandAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
