module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.logical_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_iterator;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.operator_desugaring;
import spp.asts.binary_expression_ast;
import spp.asts.boolean_literal_ast;
import spp.asts.fold_expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_drop;
import spp.lex.tokens;
import spp.utils.ice;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, TokenAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The "and" or "or" that "expr" is: written as one, or lowered to one (a
  /// chain of comparisons). Null for anything else.
  static auto AsLogical(auto &expr)
    -> decltype(expr.template To<LogicalExpressionAst>());
}

auto spp::asts::AsLogical(auto &expr)
  -> decltype(expr.template To<LogicalExpressionAst>()) {
  if (auto *const logical = expr.template To<LogicalExpressionAst>(); logical != nullptr) { return logical; }
  auto *const binary = expr.template To<BinaryExpressionAst>();
  return binary != nullptr ? binary->LoweredChain() : nullptr;
}

SPP_MOD_BEGIN
spp::asts::LogicalExpressionAst::LogicalExpressionAst(
  decltype(Lhs) &&lhs,
  decltype(TokOp) &&tok_op,
  decltype(Rhs) &&rhs) :
  Lhs(std::move(lhs)),
  TokOp(std::move(tok_op)),
  Rhs(std::move(rhs)) {
}

spp::asts::LogicalExpressionAst::~LogicalExpressionAst() = default;

auto spp::asts::LogicalExpressionAst::PosStart() const -> std::size_t {
  // Use the left hand side operand.
  return Lhs->PosStart();
}

auto spp::asts::LogicalExpressionAst::PosEnd() const -> std::size_t {
  // Use the right hand side operand.
  return Rhs->PosEnd();
}

auto spp::asts::LogicalExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<LogicalExpressionAst>(
    AstClone(Lhs),
    AstClone(TokOp),
    AstClone(Rhs));
  ast->_FoldTemps = AstCloneVec(_FoldTemps);
  ast->_IsCondition = _IsCondition;
  ast->_HeldWhenTrue = _HeldWhenTrue;
  // A clone walked where this stands, never analysed again (a receiver,
  // "InjectReceiver"; forwarding), walks this one's scope. One analysed
  // again ("HoistOnce") makes its own where it stands, as its operands
  // do: "_Analysed" is not shared, so its Stage 7 runs.
  ast->_RhsScope = _RhsScope;
  ast->_Drops = _Drops;
  return ast;
}

auto spp::asts::LogicalExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  raw_string.append("(");
  SPP_STRING_APPEND(Lhs).append(" ");
  SPP_STRING_APPEND(TokOp).append(" ");
  SPP_STRING_APPEND(Rhs).append(")");
  SPP_STRING_END;
}

auto spp::asts::LogicalExpressionAst::IsLogicalOperator(
  const lex::SppTokenType op) -> bool {
  return op == lex::SppTokenType::KW_AND or op == lex::SppTokenType::KW_OR;
}

auto spp::asts::LogicalExpressionAst::MarkCondition(
  ExpressionAst &cond) -> void {
  if (auto *const logical = AsLogical(cond); logical != nullptr) { logical->_IsCondition = true; }
}

auto spp::asts::LogicalExpressionAst::HeldWhenTrue(
  ExpressionAst const &cond) -> Vec<analyse::scopes::VariableSymbol*> {
  auto const *const logical = AsLogical(cond);
  return logical != nullptr ? logical->_HeldWhenTrue : Vec<analyse::scopes::VariableSymbol*>();
}

auto spp::asts::LogicalExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Analysed already. A clone is analysed again ("Clone").
  if (_Analysed) { return; }

  // A fold (".. and t") is the operator written between each element. One over
  // an open pack needs no check of the whole pack, as "BinaryExpressionAst" has:
  // its elements are "Bool", so copied, and none can have been moved out.
  operator_desugaring::ExpandFold(Lhs, *TokOp, Rhs, _FoldTemps, sm, meta);
  common_errors::RequirePrimary(*Lhs, sm);
  common_errors::RequirePrimary(*Rhs, sm);
  _NestChainRight();

  // An owned "Bool" each (a borrow is not one).
  const auto what = Str("\"") + TokOp->TokenData + "\" expression";
  Lhs->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequireBool(*Lhs, what, sm, meta);

  // Where an "and"'s left operand is true, what it bound holds: its
  // right operand is then analysed in a scope of its own, holding
  // those bindings. Nothing else has one (a comp argument's operator
  // is analysed off the walk, which never enters a scope it makes).
  const auto scoped = TokOp->TokenType == lex::SppTokenType::KW_AND
    and not analyse::utils::expr_utils::BoundWhenTrue(*Lhs).empty();
  if (scoped) {
    auto scope_name = ScopeBlockName::FromParts("and-rhs", {}, Rhs->PosStart());
    sm.CreateAndMoveIntoNewScope(std::move(scope_name), Nullopt);
    sm.CurrentScope->IsOperandScope = true;
    _RhsScope = sm.CurrentScope;
    _DeclareLhsBound(*sm.CurrentScope);
  }
  Rhs->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequireBool(*Rhs, what, sm, meta);
  if (scoped) { sm.MoveOutOfCurrentScope(); }
  _Analysed = true;
}

auto spp::asts::LogicalExpressionAst::_DeclareLhsBound(
  analyse::scopes::Scope &rhs_scope) const -> void {
  if (TokOp->TokenType != lex::SppTokenType::KW_AND) { return; }
  rhs_scope.DeclareBoundWhenTrue(analyse::utils::expr_utils::BoundWhenTrue(*Lhs));
}

auto spp::asts::LogicalExpressionAst::_RhsScopeIsNext(
  ScopeManager const &sm) const -> bool {
  auto next = sm.Position().It;
  return _RhsScope != nullptr and next != analyse::scopes::ScopeIterator() and *++next == _RhsScope;
}

auto spp::asts::LogicalExpressionAst::_InRhsScope(
  ScopeManager &sm, auto &&walk) const -> void {
  if (_RhsScope == nullptr) {
    walk(sm);
    return;
  }
  // Entering a scope hides its "let"s ("MoveToNextScope"), so the
  // bindings are declared once standing in it.
  if (_RhsScopeIsNext(sm)) {
    sm.MoveToNextScope();
    _DeclareLhsBound(*_RhsScope);
    walk(sm);
    sm.MoveOutOfCurrentScope();
    return;
  }
  auto rhs_sm = sm.NewManagerAt(FromPtr(_RhsScope));
  _DeclareLhsBound(*_RhsScope);
  walk(rhs_sm);
}

auto spp::asts::LogicalExpressionAst::_IsFold() const -> bool {
  // As written, or expanded already over a temporary (a clone).
  return not _FoldTemps.empty()
    or Lhs->To<FoldExpressionAst>() != nullptr or Rhs->To<FoldExpressionAst>() != nullptr;
}

auto spp::asts::LogicalExpressionAst::_NestChainRight() -> void {
  // "(a and b) and c" is "a and (b and c)": the same answer, each
  // operand run or skipped alike. Nested to the right, "c" runs on
  // "b"'s path, where what "b" made is still held: the "$is" its
  // "is" bindings view lives to the end of the operand it is made
  // in ("_Drops.RhsTemporaries"), and "c" can read them. A fold
  // (".. and t") is one operand: its "t" is not "c"'s to take.
  while (true) {
    auto *const inner = Lhs->To<LogicalExpressionAst>();
    if (inner == nullptr or inner->TokOp->TokenType != TokOp->TokenType or inner->_IsFold()) { return; }
    auto rhs = MakeUnique<LogicalExpressionAst>(std::move(inner->Rhs), std::move(TokOp), std::move(Rhs));
    TokOp = std::move(inner->TokOp);
    Lhs = std::move(inner->Lhs);
    Rhs = std::move(rhs);
  }
}

auto spp::asts::LogicalExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  for (auto const &temp : _FoldTemps) { temp->Stage8_CheckMemory(sm, meta); }

  // Both operands are checked, as at worst they both evaluate. The
  // right operand runs only when the left does not decide the
  // answer, so the two paths are joined after it.
  Lhs->Stage8_CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(*Lhs, *this, sm, meta, {.CheckMoveFromBorrowedCtx = false, .MarkMoves = false});
  // An "and" held where it is true is so through its right
  // operand: in "a and (b and c)", "b and c" is true just where
  // the whole is (given "a").
  const auto held_when_true = _IsCondition and TokOp->TokenType == lex::SppTokenType::KW_AND;
  if (held_when_true) { MarkCondition(*Rhs); }

  const auto short_circuit = memory_state::SnapshotFlow(*sm.CurrentScope);
  const auto rhs_region = drop_utils::TemporaryRegion(*sm.CurrentScope->TemporaryHome());
  _InRhsScope(sm, [&](ScopeManager &rhs_sm) {
    Rhs->Stage8_CheckMemory(rhs_sm, meta);
    mem_utils::ValidateSymbolMemory(
      *Rhs, *this, rhs_sm, meta, {.CheckMoveFromBorrowedCtx = false, .MarkMoves = false});
  });

  // A temporary the right operand declared was never made on the
  // short-circuit path, so the join never sees it. It ends with the
  // right operand, or, held where the "and" is true, is dropped only
  // where the right operand answers false (but not what a nested
  // "and" there already dropped where it answered false).
  _HeldWhenTrue.clear();
  if (held_when_true) {
    _HeldWhenTrue = rhs_region.Declared();
    _Drops.RhsTemporaries = rhs_region.Held(*Rhs, sm, meta, HeldWhenTrue(*Rhs));
  }
  else {
    _Drops.RhsTemporaries = rhs_region.End(*Rhs, sm, meta);
  }
  _JoinShortCircuit(short_circuit, rhs_region.Declared(), sm, meta);
}

auto spp::asts::LogicalExpressionAst::_JoinShortCircuit(
  analyse::utils::memory_state::ScopeSnapshot const &short_circuit,
  Vec<analyse::scopes::VariableSymbol*> const &rhs_temporaries, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  _Drops.ShortCircuit = {};
  _Drops.AfterRhs = {};
  auto const *const flow = memory_state::FlowOf(*sm.CurrentScope);
  if (flow == nullptr) { return; }

  // The values of this block and the ones around it may be held on
  // one path and not the other; only those the right operand changed
  // are joined.
  auto owners = drop_utils::OwnersAround(*sm.CurrentScope, meta);
  for (auto const *const owner : sm.CurrentScope->GetOwners()) { owners.emplace(owner, sm.CurrentScope); }
  auto syms = Vec<analyse::scopes::VariableSymbol*>();
  for (auto const *const sym : flow->States | genex::views::keys) {
    const auto on_rhs = memory_state::StateOf(*sm.CurrentScope, *sym);
    const auto on_short = memory_state::StateIn(short_circuit, *sym);
    if (genex::contains(rhs_temporaries, sym) or memory_state::SameShape(on_short, on_rhs)) { continue; }
    syms.emplace_back(const_cast<analyse::scopes::VariableSymbol*>(sym));
  }
  auto drops = drop_utils::JoinPaths(
    syms, {{&short_circuit, Lhs.get(), Lhs.get()}, {nullptr, Rhs.get(), Rhs.get()}}, owners, sm, meta);
  _Drops.ShortCircuit = std::move(drops[0]);
  _Drops.AfterRhs = std::move(drops[1]);
}

auto spp::asts::LogicalExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  for (auto const &temp : _FoldTemps) { temp->Stage11_CodeGen(sm, meta, ctx); }

  // The "and" and "or" operations cannot map from the function
  // as there is no function to map from. Instead, they have
  // manual codegen, like the "not" operator.
  const auto is_and = TokOp->TokenType == lex::SppTokenType::KW_AND;
  const auto llvm_bool_ty = llvm::Type::getInt1Ty(*ctx.Context);

  // Both operands are owned booleans, so each generates as an
  // "i1"
  const auto llvm_lhs = Lhs->Stage11_CodeGen(sm, meta, ctx);
  SPP_ASSERT(llvm_lhs->getType()->isIntegerTy(1));
  const auto func = ctx.Builder.GetInsertBlock()->getParent();
  const auto rhs_bb = llvm::BasicBlock::Create(
    *ctx.Context, "logical.rhs", func);
  const auto join_bb = llvm::BasicBlock::Create(
    *ctx.Context, "logical.join", func);

  // The short-circuit edge drops what only the right operand would
  // have taken ("_Drops.ShortCircuit"), in a block of its own. The
  // edge into the join is taken from where the builder is, as the
  // left operand may have left it in a block of its own making (a
  // "case" on the left of an "and").
  auto short_end_bb = ctx.Builder.GetInsertBlock();
  auto short_bb = join_bb;
  if (not _Drops.ShortCircuit.empty()) {
    short_bb = llvm::BasicBlock::Create(*ctx.Context, "logical.short", func);
  }
  ctx.Builder.CreateCondBr(
    llvm_lhs, is_and ? rhs_bb : short_bb, is_and ? short_bb : rhs_bb);
  if (short_bb != join_bb) {
    ctx.Builder.SetInsertPoint(short_bb);
    codegen::EmitOuterDrops(_Drops.ShortCircuit, *this, sm, meta, ctx);
    short_end_bb = ctx.Builder.GetInsertBlock();
    ctx.Builder.CreateBr(join_bb);
  }

  // Do the right-hand-side codegen (doesn't execute the LLVM,
  // just creates it), and hook it into the short-circuiting
  // mechanism.
  // The temporaries the right operand makes exist only on its
  // path, not the short-circuit one: they are dropped at its end,
  // its value being a "Bool" that borrows none of them.
  ctx.Builder.SetInsertPoint(rhs_bb);
  const auto temporaries = codegen::TemporaryDepth(ctx);
  auto llvm_rhs = static_cast<llvm::Value*>(nullptr);
  _InRhsScope(sm, [&](ScopeManager &rhs_sm) { llvm_rhs = Rhs->Stage11_CodeGen(rhs_sm, meta, ctx); });
  SPP_ASSERT(llvm_rhs->getType()->isIntegerTy(1));
  auto &home = *sm.CurrentScope->TemporaryHome();
  if (_HeldWhenTrue.empty()) {
    codegen::EndTemporaryRegion(temporaries, home, _Drops.RhsTemporaries, *Rhs, sm, meta, ctx);
  }
  else {
    // Held where the "and" is true: dropped on the right operand's
    // false edge only.
    codegen::EndTemporaryRegion(temporaries, home, {}, *Rhs, sm, meta, ctx);
    if (not _Drops.RhsTemporaries.empty() and not ctx.Builder.GetInsertBlock()->hasTerminator()) {
      const auto false_bb = llvm::BasicBlock::Create(*ctx.Context, "logical.rhs_false", func);
      const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, "logical.rhs_done", func);
      ctx.Builder.CreateCondBr(llvm_rhs, done_bb, false_bb);
      ctx.Builder.SetInsertPoint(false_bb);
      codegen::EmitOwnedDrops(home, _Drops.RhsTemporaries, *Rhs, sm, meta, ctx);
      ctx.Builder.CreateBr(done_bb);
      ctx.Builder.SetInsertPoint(done_bb);
    }
  }
  codegen::EmitOuterDrops(_Drops.AfterRhs, *this, sm, meta, ctx);
  const auto rhs_end_bb = ctx.Builder.GetInsertBlock();
  ctx.Builder.CreateBr(join_bb);

  // The short-circuit edge carries the answer the left operand
  // already gave: "false" for an "and", "true" for an "or". The
  // other edge carries whatever the right operand evaluated to.
  ctx.Builder.SetInsertPoint(join_bb);
  const auto llvm_res = ctx.Builder.CreatePHI(llvm_bool_ty, 2, "logical");
  llvm_res->addIncoming(llvm::ConstantInt::getBool(*ctx.Context, not is_and), short_end_bb);
  llvm_res->addIncoming(llvm_rhs, rhs_end_bb);
  return llvm_res;
}

auto spp::asts::LogicalExpressionAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  for (auto const &temp : _FoldTemps) { temp->EvaluateCompTime(sm, meta); }

  // Do the short-circuiting at compile time by evaluating
  // the left-hand-side, and if it is true, and we are not
  // doing an "and", then we can return true already.
  Lhs->EvaluateCompTime(sm, meta);
  const auto lhs_is_true = meta.CompTimeResult->As<BooleanLiteralAst>()->CppVal();
  const auto runs_rhs = lhs_is_true == (TokOp->TokenType == lex::SppTokenType::KW_AND);

  // Decided by the left operand, the walk goes past the right
  // operand's scope, when it is the next one.
  if (runs_rhs) {
    _InRhsScope(sm, [&](ScopeManager &rhs_sm) { Rhs->EvaluateCompTime(rhs_sm, meta); });
  }
  else if (_RhsScopeIsNext(sm)) {
    sm.MoveToNextScope();
    sm.SkipSubtree(*sm.CurrentScope);
    sm.MoveOutOfCurrentScope();
  }
}

auto spp::asts::LogicalExpressionAst::InferType(
  ScopeManager &, CompilerMetaData &) -> Shared<TypeAst> {
  // Boolean by construction: both operands are required to be, and
  // the result is one of them.
  return generate::common_types_precompiled::BoolAt(PosStart());
}

auto spp::asts::LogicalExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &) -> TypeRef {
  // Boolean by construction, as above.
  using generate::common_types_precompiled::BOOL;
  return TypeRef::Of(*BOOL, *sm.CurrentScope);
}

auto spp::asts::LogicalExpressionAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  return MakeShared<LogicalExpressionAst>(
    AstClone(Lhs->ReadExpr(sub)),
    AstClone(TokOp),
    AstClone(Rhs->ReadExpr(sub)));
}

auto spp::asts::LogicalExpressionAst::IsAllowedInDefault() const -> bool {
  // Check the left-hand-side and right-hand-side elems.
  return Lhs->IsAllowedInDefault() and Rhs->IsAllowedInDefault();
}

SPP_MOD_END
