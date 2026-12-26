module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.binary_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_compare;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.logical_expression_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::BinaryExpressionAst::BinaryExpressionAst(
  decltype(Lhs) &&lhs,
  decltype(TokOp) &&tok_op,
  decltype(Rhs) &&rhs) :
  Lhs(std::move(lhs)),
  TokOp(std::move(tok_op)),
  Rhs(std::move(rhs)) {
}

spp::asts::BinaryExpressionAst::~BinaryExpressionAst() = default;

auto spp::asts::BinaryExpressionAst::PosStart() const -> std::size_t {
  // Use the left hand side operand.
  return Lhs->PosStart();
}

auto spp::asts::BinaryExpressionAst::PosEnd() const -> std::size_t {
  // Use the right hand side operand.
  return Rhs->PosEnd();
}

auto spp::asts::BinaryExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<BinaryExpressionAst>(
    AstClone(Lhs),
    AstClone(TokOp),
    AstClone(Rhs));
}

auto spp::asts::BinaryExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  raw_string.append("(");
  SPP_STRING_APPEND(Lhs).append(" ");
  SPP_STRING_APPEND(TokOp).append(" ");
  SPP_STRING_APPEND(Rhs).append(")");
  SPP_STRING_END;
}

auto spp::asts::BinaryExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  auto first = Vec<Shared<LetStatementInitializedAst>>();
  const auto lower_to = [&](Shared<ExpressionAst> node) {
    meta.Facts->Lowered.Set(*this, {node, std::move(first)});
    node->Stage7_AnalyseSemantics(sm, meta);
  };

  // What this is lowered to takes copies of the operands, which stay as written.
  auto lhs = AstClone(Lhs);
  auto rhs = AstClone(Rhs);

  // Write a fold (".. + t") out as the operator between each element.
  auto fold = operator_desugaring::ExpandFold(lhs, *TokOp, rhs, first, sm, meta);
  if (fold.has_value() and fold->OpenPack != nullptr) {
    meta.Facts->OpenFolds.Set(*this, {std::move(fold->OpenPack), fold->OpenPackMoves});
  }

  // A fold of an arithmetic operator is a call per pair; one of a comparison is
  // a chain ("t.0 < t.1 < t.2"), below.
  const auto is_comparison = genex::contains(operator_desugaring::kBinComparisonOps, TokOp->TokenType);
  if (fold.has_value() and not is_comparison) {
    lower_to(operator_desugaring::ConvertBinExprToFnCall(*this, std::move(lhs), std::move(rhs)));
    if (const auto open = meta.Facts->OpenFolds.Find(*this)) { _CheckOpenPackFold(*open->Pack, fold->FromLeft, sm, meta); }
    return;
  }

  // A compound assignment ("x += v", that is "x.add_assign(v)") runs its value before its place, as "=" does: the
  // value may reallocate what the place points into ("v[mut 0_uz]@ += { v.append(1_u32) .. }"). A value that is
  // no place is bound first, so the place's borrow is taken after it.
  if (operator_desugaring::kBinMethods.at(TokOp->TokenType).ends_with("_assign")) {
    if (auto hoisted = expr_utils::HoistOnce(*rhs, "$assign", sm, meta); hoisted.Let != nullptr) {
      first.emplace_back(std::move(hoisted.Let));
      rhs = AstClone(hoisted.Name);
    }
  }

  // A chain of comparisons ("a < b < c", or a comparison's fold) is an "and" of
  // its pairs, run left to right and only as far as it is true.
  if (auto chain = operator_desugaring::LowerComparisonChain(*lhs, *TokOp, *rhs, sm, meta, first); chain != nullptr) {
    lower_to(std::move(chain));
    return;
  }

  // Any other is a call: "1 + 2" is "1.add(2)", that is "S32::add(1, 2)",
  // which inlines to the one instruction ("std::intrinsics::add").
  common_errors::RequirePrimary(*lhs, sm);
  common_errors::RequirePrimary(*rhs, sm);
  lower_to(operator_desugaring::ConvertBinExprToFnCall(*this, std::move(lhs), std::move(rhs)));
}

auto spp::asts::BinaryExpressionAst::_CheckOpenPackFold(
  IdentifierAst const &pack, const bool from_left, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // A fold of fewer than two is the call's to reject.
  const auto element = [&](const std::size_t i) { return expr_utils::ElementAccess(pack, i); };
  auto two = from_left
    ? MakeUnique<BinaryExpressionAst>(element(0), AstClone(TokOp), element(1))
    : MakeUnique<BinaryExpressionAst>(element(1), AstClone(TokOp), element(2));
  two->Stage7_AnalyseSemantics(sm, meta);
  const auto two_type = two->InferType(sm, meta);
  const auto all_type = InferType(sm, meta);
  if (not type_compare::TypeEq(
    TypeRef::Of(*two_type, *sm.CurrentScope), TypeRef::Of(*all_type, *sm.CurrentScope),
    *sm.CurrentScope, *sm.CurrentScope)) {
    Raise<SppTypeMismatchError>(ERR_ARGS(*two, *two_type, *this, *all_type));
  }
}

auto spp::asts::BinaryExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  const auto open = meta.Facts->OpenFolds.Find(*this);
  if (not open) {
    Ast::Stage8_CheckMemory(sm, meta);
    return;
  }

  // A fold over a template's open pack uses the whole pack, of whatever length,
  // not just the three elements it is checked on: it must hold every element
  // first, and has moved them all after, unless each is copied or (a chain of
  // comparisons) borrowed.
  auto const &lowered = meta.Facts->Lowered.Of(*this);
  for (auto const &let : lowered.First) { let->Stage8_CheckMemory(sm, meta); }
  const auto borrows = lowered.Node->To<LogicalExpressionAst>() != nullptr;
  const auto dest = borrows ? mem_utils::MoveDest::kStaysInFrame : mem_utils::MoveDest::kEscapes;
  mem_utils::ValidateSymbolMemory(
    *open->Pack, *this, sm, meta, {.CheckMoveFromBorrowedCtx = not borrows, .MarkMoves = false, .Dest = dest});
  lowered.Node->Stage8_CheckMemory(sm, meta);
  if (open->Moves and not borrows) {
    auto *const held = sm.CurrentScope->FindVarSymbol(FromPtr(open->Pack.get()));
    memory_state::StateOf(*sm.CurrentScope, *held).MovedBy(*this);
  }
}

auto spp::asts::BinaryExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  using analyse::utils::operator_desugaring::kBinComparisonOps;
  using generate::common_types_precompiled::BOOL;
  if (const auto lowered = meta.Facts->Lowered.Find(*this)) { return lowered->Node->InferTypeRef(sm, meta); }

  // Not yet analysed (a comp argument waits for the sup scopes its
  // operator is resolved through): a comparison is boolean, and
  // comp-time arithmetic keeps its left operand's type.
  return genex::contains(kBinComparisonOps, TokOp->TokenType)
    ? TypeRef::Of(*BOOL, *sm.CurrentScope)
    : Lhs->InferTypeRef(sm, meta);
}

auto spp::asts::BinaryExpressionAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  // Both operands are expressions.
  return MakeShared<BinaryExpressionAst>(
    AstClone(Lhs->ReadExpr(sub)),
    AstClone(TokOp),
    AstClone(Rhs->ReadExpr(sub)));
}

SPP_MOD_END
