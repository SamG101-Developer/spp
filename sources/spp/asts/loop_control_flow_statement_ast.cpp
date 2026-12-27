module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.loop_control_flow_statement_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.loan_utils;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_join;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.loop_conditional_expression_ast;
import spp.asts.loop_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_drop;
import spp.lex.tokens;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LoopControlFlowStatementAst::LoopControlFlowStatementAst(
  decltype(TokSeqExit) &&tok_seq_exit,
  decltype(TokSkip) &&tok_skip,
  decltype(Expr) &&expr) :
  TokSeqExit(std::move(tok_seq_exit)),
  TokSkip(std::move(tok_skip)),
  Expr(std::move(expr)) {
}

spp::asts::LoopControlFlowStatementAst::~LoopControlFlowStatementAst() = default;

auto spp::asts::LoopControlFlowStatementAst::PosStart() const -> std::size_t {
  // Use the first "exit" or "skip".
  return TokSeqExit.empty() ? TokSkip->PosStart() : TokSeqExit.front()->PosStart();
}

auto spp::asts::LoopControlFlowStatementAst::PosEnd() const -> std::size_t {
  // Use expression or "skip" or last "exit".
  return Expr ? Expr->PosEnd() : TokSkip ? TokSkip->PosEnd() : TokSeqExit.back()->PosEnd();
}

auto spp::asts::LoopControlFlowStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto p = MakeUnique<LoopControlFlowStatementAst>(
    AstCloneVec(TokSeqExit),
    AstClone(TokSkip),
    AstClone(Expr));
  return p;
}

auto spp::asts::LoopControlFlowStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(TokSeqExit, " ");
  SPP_STRING_APPEND_RAW(" ");
  SPP_STRING_APPEND(TokSkip);
  SPP_STRING_APPEND_RAW(" ");
  SPP_STRING_APPEND(Expr);
  SPP_STRING_END;
}

auto spp::asts::LoopControlFlowStatementAst::_Jumps() const -> std::size_t {
  return TokSeqExit.size() + (TokSkip != nullptr ? 1 : 0);
}

auto spp::asts::LoopControlFlowStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using generate::common_types_precompiled::VoidAt;

  // The loop it jumps to, against the loops it is in.
  const auto has_skip = TokSkip != nullptr;
  const auto num_controls = _Jumps();
  auto const &loops = meta.EnclosingLoops;

  // Check the depth of the loop is greater than or equal
  // to the number of control statements. Outside any loop
  // there is no loop to point at, so the statement stands in.
  RaiseIf<SppLoopTooManyControlFlowStatementsError>(
    num_controls > loops.size(),
    ERR_ARGS(
      not loops.empty() ? static_cast<Ast const&>(*loops.back().first->TokLoop) : *this,
      *this, num_controls, loops.size()));

  // Save and compare the loop's "exiting" type against
  // other nested loop's exit statement types.
  if (not has_skip) {
    auto expr_type = VoidAt(PosStart());

    // Analyse the expression if it is present.
    if (Expr != nullptr) {
      Expr->Stage7_AnalyseSemantics(sm, meta);
      common_errors::RequirePrimary(*Expr, sm);

      expr_type = Expr->InferType(sm, meta);
    }

    // The value goes to the loop it exits, whose "exit"s and "else"
    // agree on the loop's type there ("type_join::TypeJoin"). One
    // that diverges ("!") is no value. A bare "exit" has no
    // expression, so the loop control itself is named.
    auto const &found_at = Expr != nullptr ? *Expr->To<Ast>() : *To<Ast>();
    loops[loops.size() - num_controls].second->Give(found_at, expr_type, *sm.CurrentScope, expr_type->IsNeverType());
  }
}

auto spp::asts::LoopControlFlowStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  auto &flow = *memory_state::FlowOf(*sm.CurrentScope);
  auto &loops = flow.Loops;

  // What memory looks like on the edge to the "n"th loop out (1 is
  // the innermost): the state here, with what the scopes inside
  // that loop's own scope held released, as each of their ends
  // would; the loop's own scope outlives the edge. The walk carries
  // on past this statement, so its loans (all a release touches)
  // are put back.
  const auto n = _Jumps();
  auto const *const loop_value = n <= loops.size() ? loops[loops.size() - n].Value : nullptr;
  const auto _meta_guard = MetaGuard(meta);
  const auto held = memory_state::HeldValue::Inside(*sm.CurrentScope, loop_value, *this);
  const auto state_leaving_to = [&](memory_state::LoopFrame const &target) {
    auto &loans = memory_state::LoansOf(*sm.CurrentScope);
    auto saved_loans = loans;

    // The loop's value takes this one; no other being worked out inside the
    // loop is finished on this path, and no call is made.
    if (loop_value != nullptr and loop_value->Holder != nullptr) { held.PassTo(*loop_value->Holder); }
    for (auto const *const value : flow.Values | genex::views::drop(target.FirstValue)) {
      if (value->Holder != nullptr) { loan_utils::ReleaseLoans(loans, *value->Holder); }
    }
    for (auto const *const call : flow.Calls | genex::views::drop(target.FirstCall)) {
      loan_utils::ReleaseCallLoans(loans, *call);
    }
    auto loops_seen = 0uz;
    for (auto scope = sm.CurrentScope; scope != nullptr; scope = scope->Parent) {
      const auto is_loop = AstAs<LoopConditionalExpressionAst>(scope->AstNode) != nullptr;
      if (is_loop and ++loops_seen == n) { break; }
      drop_utils::ReleaseOwnedLoans(*scope);
    }
    auto state = memory_state::SnapshotFlow(*sm.CurrentScope);
    loans = std::move(saved_loans);
    return state;
  };

  // Check the memory state of the expression if it is present.
  // Expression is being moved into outer context, so strict
  // memory checks.
  if (Expr != nullptr) {
    meta.Value = loop_value != nullptr ? &held : nullptr;
    Expr->Stage8_CheckMemory(sm, meta);
    mem_utils::ValidateSymbolMemory(
      *Expr, *TokSeqExit.back(), sm, meta);
    mem_utils::PassLoans(*Expr, sm, meta);
  }

  // Where the jump is: its "skip", or its last "exit".
  auto const *const at = TokSkip != nullptr
    ? static_cast<Ast const*>(TokSkip.get())
    : static_cast<Ast const*>(TokSeqExit.back().get());

  // A "skip" starts another iteration of the loop it continues
  // (the innermost, or with "exit"s before it, the one after the
  // loops they leave): its state is a way into that iteration, as
  // the body's end is. An "exit" is a path out of the loop it
  // targets ("exit exit" the loop two back): its state, after its
  // value is checked, is what that loop leaves behind on it.
  if (n <= loops.size()) {
    auto &target = loops[loops.size() - n];
    (TokSkip != nullptr ? target.Skips : target.Exits).push_back({this, at, state_leaving_to(target)});
  }

  // Like a "ret", this leaves several scopes at once, so their
  // closing braces are never reached on this path and their own
  // checks never see it.
  auto drops = body_facts::JumpDrops();
  drops.Owned = drop_utils::OwnedUpToLoop(
    *at, TokSeqExit.size(), TokSkip != nullptr, sm, meta, drops.AfterJump);
  meta.Facts->Jumps.Set(*this, std::move(drops));
}

auto spp::asts::LoopControlFlowStatementAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // The loop stack is ordered outermost-first, so the innermost
  // enclosing loop is the back element.
  const auto has_skip = TokSkip != nullptr;

  // Generate the attached expression (if present) before the
  // branch, so the value is available to the phi node.
  const auto llvm_val = Expr != nullptr
    ? Expr->Stage11_CodeGen(sm, meta, ctx)
    : nullptr;

  // The target is the Nth innermost loop, N being the number of
  // "exit" tokens; a "skip" after them restarts the loop they
  // select, and a bare "skip" the innermost one. Copied, not
  // referenced: generating what the scopes deferred can generate
  // other code, whose loops grow (and move) the stack.
  const auto target = meta.LlvmLoopStack[meta.LlvmLoopStack.size() - _Jumps()];

  // The value goes into the loop's phi, so it is coerced into the
  // loop's type as any slot is ("exit Some(val=1)" into an
  // "Opt[S32]" loop).
  const auto expr_ref = Expr != nullptr and not has_skip ? Expr->InferTypeRef(sm, meta) : TypeRef();
  const auto coerced_val = Expr != nullptr and target.Type != nullptr and not has_skip
    ? codegen::CoerceToSlot(llvm_val, *target.Type, expr_ref, sm, "loop.exit.coerce", ctx)
    : llvm_val;

  // The jump skips every scope end inside the loop, so what
  // those scopes deferred runs at the jump: a "skip" stays in the
  // loop's own scope, and an "exit" leaves it too. This happens
  // before the phi edge is recorded, so the incoming block is
  // whatever it left the builder inserting into.
  auto const &drops = meta.Facts->Jumps.Of(*this);
  codegen::EmitTemporaryDrops(target.TemporaryDepth, sm, meta, ctx);
  codegen::EmitScopeExit(
      has_skip ? *target.LoopScope : *target.LoopScope->Parent, sm, meta, ctx, drops.Owned);

  codegen::EmitOuterDrops(drops.AfterJump, *this, sm, meta, ctx);

  // A "skip" starts the next iteration at the condition check.
  // It never has a value, so no phi node is involved.
  if (has_skip) {
    ctx.Builder.CreateBr(target.CondBB);
    return nullptr;
  }

  // An "exit" leaves the loop: its phi node collects the value
  // from this edge, and the "loop" hands it on from there.
  if (target.Phi != nullptr) {
    // A "!" value never reaches the phi, but the edge still needs
    // an operand of the phi's type; so does an "exit" with no value.
    auto *const phi_type = target.Phi->getType();
    const auto incoming_val = coerced_val == nullptr ? llvm::UndefValue::get(phi_type)
      : expr_ref.IsNever ? llvm::PoisonValue::get(phi_type)
      : coerced_val;
    target.Phi->addIncoming(incoming_val, ctx.Builder.GetInsertBlock());
  }
  ctx.Builder.CreateBr(target.EndBB);
  return nullptr;
}

auto spp::asts::LoopControlFlowStatementAst::Diverges(
  ScopeManager &, CompilerMetaData &) -> bool {
  // An "exit" or a "skip" always jumps, so nothing after it
  // in this scope runs.
  return true;
}

auto spp::asts::LoopControlFlowStatementAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // If there is an attached expression, return its type,
  // otherwise Void.
  using generate::common_types_precompiled::VoidAt;
  return Expr != nullptr ? Expr->InferType(sm, meta) : VoidAt(PosStart());
}

auto spp::asts::LoopControlFlowStatementAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  using generate::common_types_precompiled::VOID;
  return Expr != nullptr
    ? Expr->InferTypeRef(sm, meta)
    : TypeRef::Of(*VOID, *sm.CurrentScope);
}

SPP_MOD_END
