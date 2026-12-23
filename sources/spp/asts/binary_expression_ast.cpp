module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.binary_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.operator_desugaring;
import spp.analyse.utils.type_compare;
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
use_alias(spp::asts, TokenAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::BinaryExpressionAst::BinaryExpressionAst(
  decltype(Lhs) &&lhs,
  decltype(TokOp) &&tok_op,
  decltype(Rhs) &&rhs) :
  Lhs(std::move(lhs)),
  TokOp(std::move(tok_op)),
  Rhs(std::move(rhs)),
  _MappedFn(nullptr),
  _MappedChain(nullptr) {
  Source.OriginalPosStart = Lhs ? Lhs->PosStart() : 0;
  Source.OriginalPosEnd = Rhs ? Rhs->PosEnd() : 0;
}

spp::asts::BinaryExpressionAst::~BinaryExpressionAst() = default;

auto spp::asts::BinaryExpressionAst::PosStart() const -> std::size_t {
  // Use the left hand side operand.
  return Lhs ? Lhs->PosStart() : Source.OriginalPosStart;
}

auto spp::asts::BinaryExpressionAst::PosEnd() const -> std::size_t {
  // Use the right hand side operand.
  return Rhs ? Rhs->PosEnd() : Source.OriginalPosEnd;
}

auto spp::asts::BinaryExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<BinaryExpressionAst>(
    AstClone(Lhs),
    AstClone(TokOp),
    AstClone(Rhs));
  // The chain is not shared: a clone analysed again ("HoistOnce") analyses its
  // own ("LogicalExpressionAst::Clone").
  ast->_MappedFn = _MappedFn;
  ast->_MappedChain = AstClone(_MappedChain);
  ast->_ChainTemps = AstCloneVec(_ChainTemps);
  ast->_OpenPack = AstClone(_OpenPack);
  ast->_OpenPackMoves = _OpenPackMoves;
  ast->Source = Source;
  return ast;
}

auto spp::asts::BinaryExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  if (Lhs != nullptr) {
    raw_string.append("(");
    SPP_STRING_APPEND(Lhs).append(" ");
    SPP_STRING_APPEND(TokOp).append(" ");
    SPP_STRING_APPEND(Rhs).append(")");
  }
  else if (_MappedChain != nullptr) {
    SPP_STRING_APPEND(_MappedChain);
  }
  else {
    SPP_STRING_APPEND(_MappedFn);
  }
  SPP_STRING_END;
}

auto spp::asts::BinaryExpressionAst::LoweredChain() const -> LogicalExpressionAst* {
  return _MappedChain.get();
}

auto spp::asts::BinaryExpressionAst::_Lowered() const -> ExpressionAst& {
  if (_MappedChain != nullptr) { return *_MappedChain; }
  return *_MappedFn;
}

auto spp::asts::BinaryExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Lowered already: a clone shares the mapped call, or has a chain of its own
  // to analyse ("Clone"). What was written is gone, so is not lowered again.
  if (_MappedFn != nullptr) { return; }
  if (_MappedChain != nullptr) {
    _MappedChain->Stage7_AnalyseSemantics(sm, meta);
    return;
  }

  // Write a fold (".. + t") out as the operator between each element.
  auto fold = operator_desugaring::ExpandFold(Lhs, *TokOp, Rhs, _ChainTemps, sm, meta);
  if (fold.has_value()) {
    _OpenPack = std::move(fold->OpenPack);
    _OpenPackMoves = fold->OpenPackMoves;
  }

  // A fold of an arithmetic operator is a call per pair; one of a comparison is
  // a chain ("t.0 < t.1 < t.2"), below.
  const auto is_comparison = genex::contains(operator_desugaring::kBinComparisonOps, TokOp->TokenType);
  if (fold.has_value() and not is_comparison) {
    _MappedFn = operator_desugaring::ConvertBinExprToFnCall(*this, sm, meta);
    _MappedFn->Stage7_AnalyseSemantics(sm, meta);
    if (_OpenPack != nullptr) { _CheckOpenPackFold(fold->FromLeft, sm, meta); }
    return;
  }

  // A compound assignment ("x += v", that is "x.add_assign(v)") runs its value before its place, as "=" does: the
  // value may reallocate what the place points into ("v[mut 0_uz]@ += { v.append(1_u32) .. }"). A value that is
  // no place is bound first, so the place's borrow is taken after it.
  if (operator_desugaring::kBinMethods.at(TokOp->TokenType).ends_with("_assign")) {
    if (auto hoisted = expr_utils::HoistOnce(*Rhs, "$assign", sm, meta); hoisted.Let != nullptr) {
      _ChainTemps.emplace_back(std::move(hoisted.Let));
      Rhs = AstClone(hoisted.Name);
    }
  }

  // A chain of comparisons ("a < b < c", or a comparison's fold) is an "and" of
  // its pairs, run left to right and only as far as it is true.
  _MappedChain = operator_desugaring::LowerComparisonChain(*this, sm, meta, _ChainTemps);
  if (_MappedChain != nullptr) {
    _MappedChain->Stage7_AnalyseSemantics(sm, meta);
    return;
  }

  // Standard non-folding binary expression.
  common_errors::RequirePrimary(*Lhs, sm);
  common_errors::RequirePrimary(*Rhs, sm);
  _MappedFn = operator_desugaring::ConvertBinExprToFnCall(*this, sm, meta);
  _MappedFn->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::BinaryExpressionAst::_CheckOpenPackFold(
  const bool from_left, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // A fold of fewer than two is the call's to reject.
  const auto element = [&](const std::size_t i) { return expr_utils::ElementAccess(*_OpenPack, i); };
  auto two = from_left
    ? MakeUnique<BinaryExpressionAst>(element(0), AstClone(TokOp), element(1))
    : MakeUnique<BinaryExpressionAst>(element(1), AstClone(TokOp), element(2));
  two->Stage7_AnalyseSemantics(sm, meta);
  const auto two_type = two->InferType(sm, meta);
  const auto all_type = _MappedFn->InferType(sm, meta);
  if (not type_compare::TypeEq(
    TypeRef::Of(*two_type, *sm.CurrentScope), TypeRef::Of(*all_type, *sm.CurrentScope),
    *sm.CurrentScope, *sm.CurrentScope)) {
    Raise<SppTypeMismatchError>(ERR_ARGS(*two, *two_type, *this, *all_type));
  }
}

auto spp::asts::BinaryExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Run memory analysis on the temporary materialized
  // comparison chain values.
  for (auto const &temp : _ChainTemps) { temp->Stage8_CheckMemory(sm, meta); }

  // A fold over a template's open pack uses the whole pack, of whatever length,
  // not just the three elements it is checked on: it must hold every element
  // first, and has moved them all after, unless each is copied or (a chain of
  // comparisons) borrowed.
  const auto borrows = _MappedChain != nullptr;
  if (_OpenPack != nullptr) {
    const auto dest = borrows ? mem_utils::MoveDest::kStaysInFrame : mem_utils::MoveDest::kEscapes;
    mem_utils::ValidateSymbolMemory(
      *_OpenPack, *this, sm, meta, {.CheckMoveFromBorrowedCtx = not borrows, .MarkMoves = false, .Dest = dest});
  }
  _Lowered().Stage8_CheckMemory(sm, meta);
  if (_OpenPack != nullptr and _OpenPackMoves and not borrows) {
    auto *const held = sm.CurrentScope->FindVarSymbol(FromPtr(_OpenPack.get()));
    memory_state::StateOf(*sm.CurrentScope, *held).MovedBy(*this);
  }
}

auto spp::asts::BinaryExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Forward the code generation to the mapped function. The common
  // expressions like "1 + 2" follow these steps:
  // |- 1 + 2
  // |- 1.add(2)
  // |- S32::add(self=1, that=2) [inlined]
  //    |- std::intrinsics::add(1, 2) [inlined]
  //    |- ctx.Builder.CreateAdd(a, b)
  //    |- add #1 #2
  // This allows the optimal instruction to be used, whilst maintaining
  // the uniform function processing for all operations in s++.

  // Run codegen on the temporary materialized comparison
  // chain values.
  for (auto const &temp : _ChainTemps) { temp->Stage11_CodeGen(sm, meta, ctx); }

  return _Lowered().Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::BinaryExpressionAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Run comptime resolution on the temporary materialized
  // comparison chain values (checks validity).
  for (auto const &temp : _ChainTemps) { temp->EvaluateCompTime(sm, meta); }

  // Forward the compile-time resolution.
  _Lowered().EvaluateCompTime(sm, meta);
}

auto spp::asts::BinaryExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // Not yet analysed - a comp argument waits for the sup
  // scopes its operator is resolved through: a comparison
  // is boolean, and comp-time arithmetic keeps its left
  // operand's type.
  if (_MappedFn == nullptr and _MappedChain == nullptr) {
    using analyse::utils::operator_desugaring::kBinComparisonOps;
    if (genex::contains(kBinComparisonOps, TokOp->TokenType)) {
      return generate::common_types_precompiled::BoolAt(PosStart());
    }
    return Lhs->InferType(sm, meta);
  }

  return _Lowered().InferType(sm, meta);
}

auto spp::asts::BinaryExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // Before analysis lowers it, a comparison is boolean and
  // comp-time arithmetic keeps its left operand's type.
  using generate::common_types_precompiled::BOOL;
  if (_MappedFn == nullptr and _MappedChain == nullptr) {
    using analyse::utils::operator_desugaring::kBinComparisonOps;
    if (genex::contains(kBinComparisonOps, TokOp->TokenType)) {
      return TypeRef::Of(*BOOL, *sm.CurrentScope);
    }
    return Lhs->InferTypeRef(sm, meta);
  }
  return _Lowered().InferTypeRef(sm, meta);
}

auto spp::asts::BinaryExpressionAst::Operands() const -> Pair<ExpressionAst const*, ExpressionAst const*> {
  if (Lhs != nullptr and Rhs != nullptr) { return {Lhs.get(), Rhs.get()}; }
  if (_MappedFn == nullptr) { return {nullptr, nullptr}; }
  // "lhs.add(rhs)" as converted, or "Type::add(self=lhs, that=rhs)" once the call is elaborated.
  auto const *const access = _MappedFn->Lhs->To<PostfixExpressionAst>();
  auto const *const call = _MappedFn->Op->To<PostfixExpressionOperatorFunctionCallAst>();
  if (call == nullptr) { return {nullptr, nullptr}; }
  auto const &args = call->FnArgGroup->Args;
  if (args.size() == 2) { return {args[0]->Val.get(), args[1]->Val.get()}; }
  if (args.size() == 1 and access != nullptr and access->Lhs != nullptr) { return {access->Lhs.get(), args[0]->Val.get()}; }
  return {nullptr, nullptr};
}

auto spp::asts::BinaryExpressionAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  if (_MappedChain != nullptr) { return _MappedChain->ReadExpr(sub); }
  // Both operands are expressions, read where they are written or where analysis moved them.
  const auto [lhs, rhs] = Operands();
  if (lhs == nullptr or rhs == nullptr) { return AstCloneShared(this); }
  return MakeShared<BinaryExpressionAst>(
    AstClone(lhs->ReadExpr(sub)),
    AstClone(TokOp),
    AstClone(rhs->ReadExpr(sub)));
}

auto spp::asts::BinaryExpressionAst::IsAllowedInDefault() const -> bool {
  // Check the left-hand-side and right-hand-side elems.
  if (_MappedChain != nullptr) { return _MappedChain->IsAllowedInDefault(); }
  return
    (Lhs == nullptr or Lhs->IsAllowedInDefault()) and
    (Rhs == nullptr or Rhs->IsAllowedInDefault());
}

SPP_MOD_END
