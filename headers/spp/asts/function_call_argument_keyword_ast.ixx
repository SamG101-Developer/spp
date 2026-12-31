module;
#include <spp/macros.hpp>

export module spp.asts.function_call_argument_keyword_ast;
import spp.asts.ast_kind;
import spp.asts.function_call_argument_ast;
import spp.utils.types;
import std;

use_common(FunctionCallArgumentKeywordAst);
use(spp::asts, struct IdentifierAst);

/// A keyword argument in a function call, which forces the
/// argument to be matched by keyword rather than by index.
SPP_EXP_CLS struct spp::asts::FunctionCallArgumentKeywordAst final : FunctionCallArgumentAst {
  SPP_AST_KEY_FUNCTIONS(FunctionCallArgumentKeywordAst);

  /// The name used to refer to the argument in the function
  /// call.
  Shared<IdentifierAst> Name;

  FunctionCallArgumentKeywordAst(
    decltype(Name) name,
    decltype(Conv) &&conv,
    decltype(Val) &&val);

  ~FunctionCallArgumentKeywordAst() override;
};
