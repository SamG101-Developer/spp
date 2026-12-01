module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.operator_desugaring;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.expr_utils;
import spp.asts.ast;
import spp.asts.binary_expression_ast;
import spp.asts.boolean_literal_ast;
import spp.asts.case_expression_ast;
import spp.asts.case_expression_branch_ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_else_ast;
import spp.asts.convention_ref_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.is_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, Ast);
use_alias(spp::asts, BinaryExpressionAst);
use_alias(spp::asts, BooleanLiteralAst);
use_alias(spp::asts, CaseExpressionAst);
use_alias(spp::asts, CaseExpressionBranchAst);
use_alias(spp::asts, CasePatternVariantAst);
use_alias(spp::asts, CasePatternVariantElseAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionCallArgumentPositionalAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, InnerScopeExpressionAst);
use_alias(spp::asts, IsExpressionAst);
use_alias(spp::asts, LetStatementInitializedAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, StatementAst);
use_alias(spp::asts, TokenAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::operator_desugaring {
  /// "let <name> = value" for a chain's middle operand, declared in the block it is written in.
  static auto ChainLet(Unique<ExpressionAst> &&value, Shared<IdentifierAst> const &name)
    -> Unique<LetStatementInitializedAst>;
}

auto spp::analyse::utils::operator_desugaring::ChainLet(
  Unique<ExpressionAst> &&value, Shared<IdentifierAst> const &name)
  -> Unique<LetStatementInitializedAst> {
  auto var = MakeUnique<LocalVariableSingleIdentifierAst>(nullptr, AstClone(name), nullptr);
  return MakeUnique<LetStatementInitializedAst>(nullptr, std::move(var), nullptr, nullptr, std::move(value));
}

auto spp::analyse::utils::operator_desugaring::LowerComparisonChain(
  BinaryExpressionAst &bin_expr, ScopeManager *const sm,
  CompilerMetaData *const meta, Vec<Unique<LetStatementInitializedAst>> &temps)
  -> Unique<BinaryExpressionAst> {
  // The chain written left-nested ("((a < b) < c) < d"), as operands and the operators between them. A parenthesised
  // comparison ("(a < b) < c") is an operand, not part of the chain.
  const auto is_cmp = [](BinaryExpressionAst const &e) { return genex::contains(kBinComparisonOps, e.TokOp->TokenType); };
  auto operands = Vec<Unique<ExpressionAst>>();
  auto ops = Vec<Unique<TokenAst>>();
  auto *link = &bin_expr;
  while (true) {
    auto *const inner = link->Lhs->To<BinaryExpressionAst>();
    const auto continues = inner != nullptr and is_cmp(*link) and is_cmp(*inner);
    operands.emplace_back(std::move(link->Rhs));
    ops.emplace_back(std::move(link->TokOp));
    if (not continues) {
      operands.emplace_back(std::move(link->Lhs));
      break;
    }
    link = inner;
  }
  operands | genex::actions::reverse;
  ops | genex::actions::reverse;
  if (ops.size() == 1) {
    return MakeUnique<BinaryExpressionAst>(std::move(operands[0]), std::move(ops[0]), std::move(operands[1]));
  }

  // Each middle operand is read by the two comparisons beside it, so it is evaluated once, into a name; a place
  // already is one. Evaluated in order and only as far as the chain is true, as an "and" would: the first two before
  // the chain (the first only to keep the order when the second is bound), each later one in the block of the "and"
  // that reaches it. "a < b < c < d" is "$a < $b and { let $c = c  $b < $c and $c < d }".
  const auto n = ops.size();
  const auto name_of = [&](const std::size_t k) -> Unique<ExpressionAst> { return AstClone(operands[k]); };
  const auto bound = [&](const std::size_t k) {
    return not expr_utils::IsPlace(*operands[k], *sm->CurrentScope);
  };
  const auto cmp = [&](Unique<ExpressionAst> &&l, const std::size_t k, Unique<ExpressionAst> &&r) {
    return MakeUnique<BinaryExpressionAst>(std::move(l), std::move(ops[k]), std::move(r));
  };
  const auto and_of = [](Unique<ExpressionAst> &&l, Unique<ExpressionAst> &&r) {
    const auto pos = l->PosStart();
    return MakeUnique<BinaryExpressionAst>(std::move(l), MakeUnique<TokenAst>(pos, lex::SppTokenType::KW_AND, "and"), std::move(r));
  };

  // The first two, before the chain.
  if (bound(1)) {
    for (const auto k : {0uz, 1uz}) {
      if (auto hoisted = expr_utils::HoistOnce(*operands[k], "$cmp", sm, meta); hoisted.Let != nullptr) {
        temps.emplace_back(std::move(hoisted.Let));
        operands[k] = AstClone(hoisted.Name);
      }
    }
  }

  // Each later middle operand bound to a name first ("lets[k]"), then the rest built from the last comparison back:
  // "$k op on" last, each earlier pair "and" what follows it, in a block holding the operand it binds.
  auto lets = Vec<Unique<LetStatementInitializedAst>>(n);
  for (auto k = 2uz; k < n; ++k) {
    if (not bound(k)) { continue; }
    auto name = MakeShared<IdentifierAst>(operands[k]->PosStart(), "$cmp." + spp::utils::Uid());
    lets[k] = ChainLet(std::move(operands[k]), name);
    operands[k] = AstClone(name);
  }
  auto rest = Unique<ExpressionAst>(cmp(name_of(n - 1), n - 1, std::move(operands[n])));
  for (auto k = n - 1; k >= 2; --k) {
    rest = and_of(cmp(name_of(k - 1), k - 1, name_of(k)), std::move(rest));
    if (lets[k] == nullptr) { continue; }
    const auto pos = lets[k]->PosStart();
    auto members = Vec<Unique<StatementAst>>();
    members.emplace_back(std::move(lets[k]));
    members.emplace_back(std::move(rest));
    rest = MakeUnique<InnerScopeExpressionAst>(
      MakeUnique<TokenAst>(pos, lex::SppTokenType::TK_LEFT_CURLY_BRACE, "{"), std::move(members),
      MakeUnique<TokenAst>(pos, lex::SppTokenType::TK_RIGHT_CURLY_BRACE, "}"));
  }
  return and_of(cmp(name_of(0), 0, name_of(1)), std::move(rest));
}

auto spp::analyse::utils::operator_desugaring::ConvertBinExprToFnCall(
  BinaryExpressionAst &bin_expr, ScopeManager *sm,
  CompilerMetaData *meta) -> Unique<PostfixExpressionAst> {
  // Get the method names based on the operator token. For
  // example, `1 + 2` is the same as `1.add(2)` (which after
  // further processing is `S32::add(1, 2)`).
  auto method_name = kBinMethods.at(bin_expr.TokOp->TokenType);
  auto method_name_wrapped = IdentifierAst::MappedFromTok(
    *bin_expr.TokOp, std::move(method_name));

  // Construct the field access ast using the previously
  // determined name, and then wrap the function call operator,
  // ready for argument injection from the operands.
  auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    nullptr, std::move(method_name_wrapped));
  auto field_access = MakeUnique<PostfixExpressionAst>(
    std::move(bin_expr.Lhs), std::move(field));
  auto fn_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, nullptr, nullptr);

  // Inject the arguments for the function call, applying the
  // conventions in the standard way enforced by the operator
  // classes.
  auto conv = genex::contains(kBinComparisonOps, bin_expr.TokOp->TokenType)
    ? MakeUnique<ConventionRefAst>(nullptr)
    : nullptr;
  auto arg = MakeUnique<FunctionCallArgumentPositionalAst>(
    std::move(conv), nullptr, std::move(bin_expr.Rhs));
  fn_call->FnArgGroup->Args.emplace_back(std::move(arg));
  fn_call->Source.OriginalExpr = &bin_expr;

  // Finally combine the function call ast with the field access
  // ast into a postfix expression.
  auto new_ast = MakeUnique<PostfixExpressionAst>(
    std::move(field_access), std::move(fn_call));
  return new_ast;
}

auto spp::analyse::utils::operator_desugaring::ConvertIsExprToCase(
  IsExpressionAst const &is_expr, Unique<ExpressionAst> &&subject, ScopeManager *, CompilerMetaData *)
  -> Unique<CaseExpressionAst> {
  // Construct the expression-pattern based on the
  // right-hand-side of the "x is Type".
  auto pattern = AstClone(is_expr.Rhs);
  auto patterns = Vec<Unique<CasePatternVariantAst>>();
  patterns.emplace_back(std::move(pattern));

  // Construct the case expression branch that contains the
  // pattern, yielding "true", and an "else" branch yielding
  // "false".
  const auto pos = is_expr.PosStart();
  auto match_members = Vec<Unique<StatementAst>>();
  match_members.emplace_back(BooleanLiteralAst::True(pos));
  auto match_body = MakeUnique<InnerScopeExpressionAst>(
    nullptr, std::move(match_members), nullptr);

  auto no_match_members = Vec<Unique<StatementAst>>();
  no_match_members.emplace_back(BooleanLiteralAst::False(pos));
  auto no_match_body = MakeUnique<InnerScopeExpressionAst>(
    nullptr, std::move(no_match_members), nullptr);

  auto else_patterns = Vec<Unique<CasePatternVariantAst>>();
  else_patterns.emplace_back(MakeUnique<CasePatternVariantElseAst>(nullptr));

  auto branch = MakeUnique<CaseExpressionBranchAst>(
    AstClone(is_expr.TokOp), std::move(patterns), nullptr, std::move(match_body));
  auto else_branch = MakeUnique<CaseExpressionBranchAst>(
    nullptr, std::move(else_patterns), nullptr, std::move(no_match_body));
  auto branches = Vec<Unique<CaseExpressionBranchAst>>();
  branches.emplace_back(std::move(branch));
  branches.emplace_back(std::move(else_branch));

  // Construct and return the case expression AST.
  auto case_expr = MakeUnique<CaseExpressionAst>(
    nullptr, std::move(subject), nullptr, std::move(branches));
  case_expr->LoweredFromIsExpr = true;
  return case_expr;
}

auto spp::analyse::utils::operator_desugaring::CheckIndexable(
  Ast const &op,
  ExpressionAst &lhs,
  ScopeManager *sm,
  CompilerMetaData *meta)
  -> void {
  // Checked here, not left to the method lookup: the parse of "a[..]" is ambiguous with generic arguments.
  const auto lhs_type = lhs.InferType(sm, meta);
  const auto type_sym = sm->CurrentScope->FindTypeSymbol(lhs_type.get());
  RaiseIf<errors::SppMemberAccessNonIndexableError>(
    type_sym == nullptr or type_sym->LinkedScope == nullptr or lhs_type->IsCompilerGeneratedType(),
    ERR_ARGS(lhs, *lhs_type, op));
}

auto spp::analyse::utils::operator_desugaring::MapToMethodCall(
  Ast &op,
  ExpressionAst &lhs,
  const std::size_t pos,
  const StrView method,
  Vec<Unique<ExpressionAst>> &&args,
  ScopeManager *sm,
  CompilerMetaData *meta)
  -> Shared<PostfixExpressionAst> {
  auto arg_group = MakeUnique<FunctionCallArgumentGroupAst>(nullptr, Vec<Unique<FunctionCallArgumentAst>>{}, nullptr);
  for (auto &&arg : args) {
    arg_group->Args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(nullptr, nullptr, std::move(arg)));
  }

  auto field_name = MakeUnique<IdentifierAst>(
    pos, Str(method));
  auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    nullptr, std::move(field_name));
  auto member_access = PostfixExpressionAst::NewOverAnalysedLhs(
    AstClone(&lhs), std::move(field));
  auto fn_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, std::move(arg_group), nullptr);
  fn_call->Source.OriginalExpr = &op;
  auto mapped = MakeShared<PostfixExpressionAst>(std::move(member_access), std::move(fn_call));
  mapped->Stage7_AnalyseSemantics(sm, meta);
  return mapped;
}
