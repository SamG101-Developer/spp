module;
#include <spp/macros.hpp>

export module spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(GenericParameterTypeConstraintsAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::GenericParameterTypeConstraintsAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(GenericParameterTypeConstraintsAst);

  /// The ":" token that introduces the inline constraints.
  lex::Token TokColon;

  /// The constraints for the generic type parameter. Any
  /// generic argument passed into the generic parameter must
  /// satisfy these constraints.
  Vec<Shared<TypeAst>> Constraints;

  static auto NewEmpty() -> Unique<GenericParameterTypeConstraintsAst>;

  GenericParameterTypeConstraintsAst(
    lex::Token tok_colon,
    Vec<Unique<TypeAst>> &&constraints);

  ~GenericParameterTypeConstraintsAst() override;

  /// Analyse each constraint where it is written ("sm"), and record what it
  /// names: part of its parameter's header.
  auto Resolve(ScopeManager &sm, CompilerMetaData &meta) const -> void;

};
