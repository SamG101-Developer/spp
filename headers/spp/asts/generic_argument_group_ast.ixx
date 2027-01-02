module;
#include <spp/macros.hpp>

export module spp.asts.generic_argument_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.lex.tokens;
import spp.utils.ptr;
import spp.utils.types;
import std;

use_common(GenericArgumentGroupAst);
use(spp::asts, struct ExpressionAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct GenericSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericParameterGroupAst);

SPP_EXP_CLS struct spp::asts::GenericArgumentGroupAst final : Ast {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(GenericArgumentGroupAst);

  /// The "[" token that opens the generic argument group.
  lex::Token TokL;

  /// The arguments in the group. This can contain both
  /// positional and keyword arguments.
  Vec<Unique<GenericArgumentAst>> Args;

  /// The "]" token that closes the generic argument group.
  lex::Token TokR;

  static auto NewEmpty() -> Unique<GenericArgumentGroupAst>;

  static auto FromParams(GenericParameterGroupAst const &generic_params) -> Unique<GenericArgumentGroupAst>;

  GenericArgumentGroupAst(
    lex::Token tok_l,
    decltype(Args) &&args,
    lex::Token tok_r);

  ~GenericArgumentGroupAst() override;

  auto operator==(GenericArgumentGroupAst const &other) const -> bool;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// The keyword argument named "key", of either kind.
  auto At(const char *key) const -> GenericArgumentAst const*;

  SPP_ATTR_NODISCARD auto GetTypeArgs() const -> Vec<GenericArgumentAst*>;

  SPP_ATTR_NODISCARD auto GetCompArgs() const -> Vec<GenericArgumentAst*>;

  SPP_ATTR_NODISCARD auto GetKeywordArgs() const -> Vec<GenericArgumentAst*>;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::GenericArgumentGroupAst)
