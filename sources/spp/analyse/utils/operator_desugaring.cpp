module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.operator_desugaring;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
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
import spp.asts.logical_expression_ast;
import spp.asts.pattern_guard_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.functions;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::utils::body_facts, WholePack);
use_alias(spp::asts, Ast);
use_alias(spp::asts, BinaryExpressionAst);
use_alias(spp::asts, BooleanLiteralAst);
use_alias(spp::asts, CaseExpressionAst);
use_alias(spp::asts, CaseExpressionBranchAst);
use_alias(spp::asts, CasePatternVariantAst);
use_alias(spp::asts, CasePatternVariantElseAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FoldExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionCallArgumentPositionalAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, InnerScopeExpressionAst);
use_alias(spp::asts, IsExpressionAst);
use_alias(spp::asts, LetStatementInitializedAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts, LogicalExpressionAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, StatementAst);
use_alias(spp::asts, TokenAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::operator_desugaring {
  /// Analyse a fold's tuple operand, once: anything but a name is bound to a
  /// temporary (added to "temps"), which "operand" then names, as the fold
  /// reads an element off it per element.
  static auto BindFoldOperand(
    Unique<ExpressionAst> &operand, Vec<Shared<LetStatementInitializedAst>> &temps,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// A fold's tuple or pack operand ("t" in ".. + t" or "t + ..") bound and
  /// checked, and each of its elements read off it in order ("t.0", "t.1", ...;
  /// a closed pack's are its parameters, "xs#0", ...), analysed. It must have
  /// at least two elements; "tok" (the "..") is named in the error too. An
  /// open pack gives three, and is recorded in "fold".
  static auto FoldElements(
    Unique<ExpressionAst> &tuple, Ast const &tok, Fold &fold,
    Vec<Shared<LetStatementInitializedAst>> &temps, ScopeManager &sm,
    CompilerMetaData &meta) -> Vec<Unique<ExpressionAst>>;
}

auto spp::analyse::utils::operator_desugaring::BindFoldOperand(
  Unique<ExpressionAst> &operand, Vec<Shared<LetStatementInitializedAst>> &temps, ScopeManager &sm,
  CompilerMetaData &meta) -> void {
  // Each element is read off it, so it is evaluated once ("HoistOnce"): a place where it is, anything else into a
  // temporary.
  if (auto hoisted = expr_utils::HoistOnce(*operand, "$fold", sm, meta); hoisted.Let != nullptr) {
    temps.emplace_back(std::move(hoisted.Let));
    operand = AstClone(hoisted.Name);
  }

  // A name may be a pack, which a fold names whole ("AllowPackWhole").
  const auto _pack_guard = spp::utils::functions::ScopedAssign(
    meta.AllowPackWhole, true);
  operand->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::analyse::utils::operator_desugaring::FoldElements(
  Unique<ExpressionAst> &tuple, Ast const &tok, Fold &fold, Vec<Shared<LetStatementInitializedAst>> &temps,
  ScopeManager &sm, CompilerMetaData &meta)
  -> Vec<Unique<ExpressionAst>> {
  IMPORT_UTILS;
  BindFoldOperand(tuple, temps, sm, meta);
  common_errors::RequirePrimary(*tuple, sm);

  // The elements, read off as a spread reads them ("ExpandTupleSpread": a closed pack's parameters "xs#0", ..., or a
  // tuple's "t.0", ...), each analysed. The operand is a place by now, so nothing more is hoisted.
  const auto elements_of = [&] {
    auto spread = expr_utils::ExpandTupleSpread(*tuple, *tuple, sm, meta);
    for (auto const &elem : spread->Elems) { elem->Stage7_AnalyseSemantics(sm, meta); }
    return std::move(spread->Elems);
  };

  // A closed pack has at least two elements.
  auto const *const pack_name = tuple->To<IdentifierAst>();
  auto const *const pack = pack_name != nullptr ? sm.CurrentScope->FindVarSymbol(FromPtr(pack_name)) : nullptr;
  if (pack != nullptr and pack->Pack.has_value() and not pack->Pack->Open) {
    if (pack->Pack->Elements.size() < 2) {
      const auto tuple_type = tuple->InferType(sm, meta);
      Raise<SppInvalidBinaryFoldExpressionError>(ERR_ARGS(*tuple, *tuple_type, pack->Pack->Elements.size()));
    }
    return elements_of();
  }

  // An open pack, or a value of an open tuple (a fold's results over an open
  // pack, "(..xs)"): of unknown length, so three elements are read off it
  // ("xs.0", "xs.1", "xs.2"). A fold of two and of three are then checked to
  // agree on their type ("BinaryExpressionAst::_CheckOpenPackFold"), so each
  // element more keeps it, whatever the length.
  const auto open_ref = tuple->InferTypeRef(sm, meta);
  if (type_compare::IsOpenTuple(open_ref.WithoutConvention(), *sm.CurrentScope) and tuple->To<IdentifierAst>() != nullptr) {
    fold.OpenPack = AstClone(tuple->To<IdentifierAst>());
    auto elems = Vec<Unique<ExpressionAst>>();
    for (auto i = 0uz; i < 3; ++i) {
      auto elem = expr_utils::ElementAccess(*tuple, i);
      elem->Stage7_AnalyseSemantics(sm, meta);
      elems.emplace_back(std::move(elem));
    }
    return elems;
  }

  // The operand is a tuple (Todo: maybe allow arrays too?) of at
  // least two elements.
  const auto tuple_ref = tuple->InferTypeRef(sm, meta);
  if (not type_predicates::IsTypeTuple(tuple_ref, *sm.CurrentScope)) {
    const auto tuple_type = tuple->InferType(sm, meta);
    Raise<SppMemberAccessNonIndexableError>(ERR_ARGS(*tuple, *tuple_type, tok));
  }
  const auto num_elems = tuple_ref.Symbol->TypeArgRefs().size();
  if (num_elems < 2) {
    const auto tuple_type = tuple->InferType(sm, meta);
    Raise<SppInvalidBinaryFoldExpressionError>(ERR_ARGS(*tuple, *tuple_type, num_elems));
  }
  return elements_of();
}

auto spp::analyse::utils::operator_desugaring::UseWhole(
  Shared<IdentifierAst> name, const bool borrows, ScopeManager const &sm) -> WholePack {
  // A borrowed tuple's elements are read through the borrow, as a pack of borrows' are.
  auto const &sym = *sm.CurrentScope->FindVarSymbol(FromPtr(name.get()));
  const auto whole = sym.TypeRefIn(*sm.CurrentScope);
  const auto element = sym.Pack.has_value()
    ? TypeRef::Of(*sym.Pack->Element, *sm.CurrentScope)
    : type_compare::OpenTupleElement(whole.WithoutConvention(), 0, *sm.CurrentScope);
  const auto moves = not borrows and not whole.IsBorrowed() and not element.IsBorrowed()
    and (element.Symbol == nullptr or not element.Symbol->IsCopyable());
  return {.Name = std::move(name), .Borrows = borrows, .Moves = moves};
}

auto spp::analyse::utils::operator_desugaring::MakeOperator(
  Unique<ExpressionAst> &&lhs, Unique<TokenAst> &&tok_op, Unique<ExpressionAst> &&rhs)
  -> Unique<ExpressionAst> {
  if (LogicalExpressionAst::IsLogicalOperator(tok_op->TokenType)) {
    return MakeUnique<LogicalExpressionAst>(std::move(lhs), std::move(tok_op), std::move(rhs));
  }
  return MakeUnique<BinaryExpressionAst>(std::move(lhs), std::move(tok_op), std::move(rhs));
}

auto spp::analyse::utils::operator_desugaring::OperationOf(
  ExpressionAst const &expr) -> Opt<Operation> {
  if (auto const *const logical = expr.To<LogicalExpressionAst>(); logical != nullptr) {
    return Operation{.Op = logical->TokOp->TokenType, .Lhs = *logical->Lhs, .Rhs = *logical->Rhs};
  }
  auto const *const binary = expr.To<BinaryExpressionAst>();
  if (binary == nullptr) { return Nullopt; }
  return Operation{.Op = binary->TokOp->TokenType, .Lhs = *binary->Lhs, .Rhs = *binary->Rhs};
}

auto spp::analyse::utils::operator_desugaring::ExpandFold(
  Unique<ExpressionAst> &lhs, TokenAst const &tok_op, Unique<ExpressionAst> &rhs,
  Vec<Shared<LetStatementInitializedAst>> &temps, ScopeManager &sm, CompilerMetaData &meta) -> Opt<Fold> {
  auto fold = Fold();
  fold.FromLeft = lhs->To<FoldExpressionAst>() != nullptr;
  if (not fold.FromLeft and rhs->To<FoldExpressionAst>() == nullptr) { return Nullopt; }

  // A comparison's fold is a chain, which reads the same from either end, so it is nested from the left.
  auto elems = fold.FromLeft
    ? FoldElements(rhs, *lhs, fold, temps, sm, meta)
    : FoldElements(lhs, *rhs, fold, temps, sm, meta);
  if (fold.FromLeft or genex::contains(kBinComparisonOps, tok_op.TokenType)) {
    lhs = std::move(elems[0]);
    rhs = std::move(elems[1]);
    for (auto &&elem : elems | genex::views::move | genex::views::drop(2)) {
      lhs = MakeOperator(std::move(lhs), AstClone(&tok_op), std::move(rhs));
      rhs = std::move(elem);
    }
  }
  else {
    lhs = std::move(elems[elems.size() - 2]);
    rhs = std::move(elems[elems.size() - 1]);
    for (auto &&elem : elems | genex::views::move_reverse | genex::views::drop(2)) {
      rhs = MakeOperator(std::move(lhs), AstClone(&tok_op), std::move(rhs));
      lhs = std::move(elem);
    }
  }
  return fold;
}

auto spp::analyse::utils::operator_desugaring::ComparisonChainOf(
  ExpressionAst const &lhs, TokenAst const &tok_op, ExpressionAst const &rhs) -> Opt<ComparisonChain> {
  const auto is_cmp = [](TokenAst const &op) { return genex::contains(kBinComparisonOps, op.TokenType); };
  auto const *link = lhs.To<BinaryExpressionAst>();
  if (link == nullptr or not is_cmp(tok_op) or not is_cmp(*link->TokOp)) { return Nullopt; }
  auto chain = ComparisonChain{.Operands = {&rhs}, .Ops = {&tok_op}};
  auto const *left = &lhs;
  for (; link != nullptr and is_cmp(*link->TokOp); link = left->To<BinaryExpressionAst>()) {
    chain.Operands.emplace_back(link->Rhs.get());
    chain.Ops.emplace_back(link->TokOp.get());
    left = link->Lhs.get();
  }
  chain.Operands.emplace_back(left);
  chain.Operands | genex::actions::reverse;
  chain.Ops | genex::actions::reverse;
  return chain;
}

auto spp::analyse::utils::operator_desugaring::LowerComparisonChain(
  ExpressionAst const &lhs, TokenAst const &tok_op, ExpressionAst const &rhs, ScopeManager &sm,
  CompilerMetaData &meta, Vec<Shared<LetStatementInitializedAst>> &temps)
  -> Unique<LogicalExpressionAst> {
  const auto chain = ComparisonChainOf(lhs, tok_op, rhs);
  if (not chain.has_value()) { return nullptr; }
  auto const &ops = chain->Ops;
  auto operands = chain->Operands
    | genex::views::transform([](auto const *operand) { return AstClone(operand); })
    | genex::to<Vec>();

  // Each middle operand is read by the two comparisons beside it, so it is evaluated once, into a name; a place
  // already is one. Evaluated in order and only as far as the chain is true, as an "and" would: the first two before
  // the chain (the first only to keep the order when the second is bound), each later one in the block of the "and"
  // that reaches it. "a < b < c < d" is "$a < $b and { let $c = c  $b < $c and $c < d }".
  const auto n = ops.size();
  const auto name_of = [&](const std::size_t k) -> Unique<ExpressionAst> { return AstClone(operands[k]); };
  const auto bound = [&](const std::size_t k) {
    return not expr_utils::IsPlace(*operands[k], *sm.CurrentScope);
  };
  const auto cmp = [&](Unique<ExpressionAst> &&l, const std::size_t k, Unique<ExpressionAst> &&r) {
    return MakeUnique<BinaryExpressionAst>(std::move(l), AstClone(ops[k]), std::move(r));
  };
  const auto and_of = [](Unique<ExpressionAst> &&l, Unique<ExpressionAst> &&r) {
    const auto pos = l->PosStart();
    return MakeUnique<LogicalExpressionAst>(std::move(l), MakeUnique<TokenAst>(pos, lex::SppTokenType::KW_AND, "and"), std::move(r));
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
    lets[k] = MakeLet(AstClone(name), std::move(operands[k]));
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
  BinaryExpressionAst &bin_expr, Unique<ExpressionAst> &&lhs, Unique<ExpressionAst> &&rhs)
  -> Unique<PostfixExpressionAst> {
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
    std::move(lhs), std::move(field));
  auto fn_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, nullptr, nullptr);

  // Inject the arguments for the function call, applying the
  // conventions in the standard way enforced by the operator
  // classes.
  auto conv = genex::contains(kBinComparisonOps, bin_expr.TokOp->TokenType)
    ? MakeUnique<ConventionRefAst>(nullptr)
    : nullptr;
  auto arg = MakeUnique<FunctionCallArgumentPositionalAst>(
    std::move(conv), nullptr, std::move(rhs));
  fn_call->FnArgGroup->Args.emplace_back(std::move(arg));
  fn_call->Source.OriginalExpr = &bin_expr;

  // Finally combine the function call ast with the field access
  // ast into a postfix expression.
  auto new_ast = MakeUnique<PostfixExpressionAst>(
    std::move(field_access), std::move(fn_call));
  return new_ast;
}

auto spp::analyse::utils::operator_desugaring::ConvertIsExprToCase(
  IsExpressionAst const &is_expr, Unique<ExpressionAst> &&subject, ScopeManager &, CompilerMetaData &)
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
  match_members.emplace_back(BooleanLiteralAst::FromCppVal(true, pos));
  auto match_body = MakeUnique<InnerScopeExpressionAst>(
    nullptr, std::move(match_members), nullptr);

  auto no_match_members = Vec<Unique<StatementAst>>();
  no_match_members.emplace_back(BooleanLiteralAst::FromCppVal(false, pos));
  auto no_match_body = MakeUnique<InnerScopeExpressionAst>(
    nullptr, std::move(no_match_members), nullptr);

  auto branches = Vec<Unique<CaseExpressionBranchAst>>();
  branches.emplace_back(MakeUnique<CaseExpressionBranchAst>(
    AstClone(is_expr.TokOp), std::move(patterns), nullptr, std::move(match_body)));
  branches.emplace_back(CaseExpressionBranchAst::Else(std::move(no_match_body), nullptr));

  // Construct and return the case expression AST.
  return MakeUnique<CaseExpressionAst>(
    nullptr, std::move(subject), nullptr, std::move(branches));
}

auto spp::analyse::utils::operator_desugaring::CheckIndexable(
  Ast const &op,
  ExpressionAst &lhs,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> void {
  // Checked here, not left to the method lookup: the parse of "a[..]" is ambiguous with generic arguments.
  const auto lhs_type = lhs.InferType(sm, meta);
  const auto type_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(lhs_type.get()));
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
  ScopeManager &sm,
  CompilerMetaData &meta,
  const bool lowered)
  -> Shared<PostfixExpressionAst> {
  auto arg_group = MakeUnique<FunctionCallArgumentGroupAst>(nullptr, Vec<Unique<FunctionCallArgumentAst>>{}, nullptr);
  for (auto &&arg : args) {
    arg_group->Args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(nullptr, nullptr, std::move(arg)));
  }
  return MapToMethodCall(op, lhs, pos, method, std::move(arg_group), sm, meta, lowered);
}

auto spp::analyse::utils::operator_desugaring::MapToMethodCall(
  Ast &op,
  ExpressionAst &lhs,
  const std::size_t pos,
  const StrView method,
  Unique<FunctionCallArgumentGroupAst> &&arg_group,
  ScopeManager &sm,
  CompilerMetaData &meta,
  const bool lowered)
  -> Shared<PostfixExpressionAst> {
  auto field_name = MakeUnique<IdentifierAst>(
    pos, Str(method));
  auto field = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(
    nullptr, std::move(field_name));
  field->Source.Lowered = lowered;
  auto member_access = PostfixExpressionAst::NewOverAnalysedLhs(
    AstClone(&lhs), std::move(field));
  auto fn_call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    nullptr, std::move(arg_group), nullptr);
  fn_call->Source.OriginalExpr = &op;
  auto mapped = MakeShared<PostfixExpressionAst>(std::move(member_access), std::move(fn_call));
  mapped->Stage7_AnalyseSemantics(sm, meta);
  return mapped;
}
