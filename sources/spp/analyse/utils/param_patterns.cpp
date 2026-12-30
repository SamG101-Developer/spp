module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.param_patterns;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.asts.expression_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionParameterGroupAst);
use_alias(spp::asts, GenericParameterGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, InnerScopeExpressionAst);
use_alias(spp::asts, LetStatementInitializedAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts, StatementAst);
use_alias(spp::asts, TokenAst);

namespace spp::analyse::utils::param_patterns {
  /// Whether a parameter of "params" is written as a pattern.
  static auto HasPattern(FunctionParameterGroupAst const &params) -> bool;

  /// The "let" that "member" is, if "MoveIntoBody" put it there.
  static auto PatternLet(StatementAst const &member) -> LetStatementInitializedAst const*;
}

auto spp::analyse::utils::param_patterns::HasPattern(
  FunctionParameterGroupAst const &params) -> bool {
  return genex::any_of(params.Params, [](auto const &param) {
    return param->Var->template To<LocalVariableSingleIdentifierAst>() == nullptr;
  });
}

auto spp::analyse::utils::param_patterns::PatternLet(
  StatementAst const &member) -> LetStatementInitializedAst const* {
  // The lexer has no "$" token, and no other hidden name starts with a
  // number.
  auto const *const let = member.To<LetStatementInitializedAst>();
  auto const *const name = let != nullptr ? let->Val->To<IdentifierAst>() : nullptr;
  return name != nullptr and name->Val.size() > 1 and name->Val[0] == '$' and name->Val[1] >= '0'
    and name->Val[1] <= '9' ? let : nullptr;
}

auto spp::analyse::utils::param_patterns::MoveIntoBody(
  FunctionParameterGroupAst &params, Vec<Unique<StatementAst>> &body) -> void {
  auto lets = Vec<Unique<StatementAst>>();
  for (auto i = 0uz; i < params.Params.size(); ++i) {
    auto &var = params.Params[i]->Var;
    if (var->To<LocalVariableSingleIdentifierAst>() != nullptr) { continue; }
    const auto pos = var->PosStart();
    auto name = "$" + std::to_string(i);
    for (auto const &bound : var->ExtractNames()) { name += "," + bound->Val; }
    lets.emplace_back(asts::MakeLet(std::move(var), MakeUnique<IdentifierAst>(pos, Str(name))));
    var = MakeUnique<LocalVariableSingleIdentifierAst>(
      nullptr, MakeShared<IdentifierAst>(pos, Str(name)), nullptr);
  }
  body.insert(body.begin(), std::make_move_iterator(lets.begin()), std::make_move_iterator(lets.end()));
}

auto spp::analyse::utils::param_patterns::MoveIntoBody(
  FunctionParameterGroupAst &params, Unique<ExpressionAst> &body) -> void {
  using lex::SppTokenType;
  if (not HasPattern(params)) { return; }
  if (body->To<InnerScopeExpressionAst>() == nullptr) {
    const auto start = body->PosStart();
    const auto end = body->PosEnd();
    auto members = Vec<Unique<StatementAst>>();
    members.emplace_back(std::move(body));
    body = MakeUnique<InnerScopeExpressionAst>(
      MakeUnique<TokenAst>(start, SppTokenType::TK_LEFT_CURLY_BRACE, "{"), std::move(members),
      MakeUnique<TokenAst>(end, SppTokenType::TK_RIGHT_CURLY_BRACE, "}"));
  }
  MoveIntoBody(params, body->To<InnerScopeExpressionAst>()->Members);
}

auto spp::analyse::utils::param_patterns::CheckNames(
  FunctionParameterGroupAst const &params, Vec<Unique<StatementAst>> const &body,
  const Opt<GenericParameterGroupAst const&> generics) -> void {
  // The parameters' own names are checked against each other with them.
  IMPORT_UTILS;
  auto names = params.Params
    | genex::views::transform([](auto const &param) { return param->ExtractName(); })
    | genex::to<Vec>();
  for (auto const &member : body) {
    auto const *const let = PatternLet(*member);
    if (let == nullptr) { break; }
    names.append_range(let->Var->ExtractNames());
  }
  const auto twice = names | genex::views::duplicates({}, genex::meta::deref) | genex::to<Vec>();
  RaiseIf<SppIdentifierDuplicateError>(
    not twice.empty(), ERR_ARGS(*twice[0], *twice[1], "keyword function-argument"));
  if (not generics.has_value()) { return; }

  for (auto const *const generic : generics->GetCompParams()) {
    const auto same = genex::find_if(names, [generic](auto const &name) {
      return name->NameId() == generic->Name->LastTypePart()->NameId();
    });
    RaiseIf<SppIdentifierDuplicateError>(same != names.end(), ERR_ARGS(*generic->Name, **same, "parameter"));
  }
}

auto spp::analyse::utils::param_patterns::FirstWritten(
  Vec<Unique<StatementAst>> const &body) -> Opt<StatementAst const&> {
  for (auto const &member : body) {
    if (PatternLet(*member) == nullptr) { return *member; }
  }
  return Nullopt;
}
