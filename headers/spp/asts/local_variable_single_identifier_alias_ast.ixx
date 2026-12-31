module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(LocalVariableSingleIdentifierAliasAst);
use(spp::asts, struct IdentifierAst);

SPP_EXP_CLS struct spp::asts::LocalVariableSingleIdentifierAliasAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(LocalVariableSingleIdentifierAliasAst);

  /// The "as" token separating the identifier from its alias.
  lex::Token TokAs;

  /// The alias for the local variable. This will be the name
  /// on the symbol that is introduced.
  Shared<IdentifierAst> Name;

  LocalVariableSingleIdentifierAliasAst(
    lex::Token tok_as,
    decltype(Name) &&name);

  ~LocalVariableSingleIdentifierAliasAst() override;
};
