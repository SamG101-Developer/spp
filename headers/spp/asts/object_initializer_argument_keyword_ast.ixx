module;
#include <spp/macros.hpp>

export module spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.ast_kind;
import spp.asts.object_initializer_argument_ast;
import spp.utils.types;
import std;

use_common(ObjectInitializerArgumentKeywordAst);

/// A keyword argument in an object initializer. It forces the
/// argument to be matched by a keyword rather than a
/// shorthand value.
SPP_EXP_CLS struct spp::asts::ObjectInitializerArgumentKeywordAst final : ObjectInitializerArgumentAst {
  SPP_AST_KEY_FUNCTIONS(ObjectInitializerArgumentKeywordAst);

  ObjectInitializerArgumentKeywordAst(
    decltype(Name) name,
    decltype(Val) &&val);

  ~ObjectInitializerArgumentKeywordAst() override;
};
