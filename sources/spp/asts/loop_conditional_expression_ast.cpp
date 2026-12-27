module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.loop_conditional_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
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
import spp.analyse.utils.type_predicates;
import spp.asts.boolean_literal_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_ast;
import spp.asts.logical_expression_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.asts.loop_else_statement_ast;
import spp.asts.loop_iterable_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LoopConditionalExpressionAst::LoopConditionalExpressionAst(
  decltype(TokLoop) &&tok_loop,
  decltype(Cond) &&cond,
  decltype(Body) &&body,
  decltype(ElseBlock) &&else_block) :
  LoopExpressionAst(std::move(tok_loop), std::move(body), std::move(else_block)),
  Cond(std::move(cond)) {
}

spp::asts::LoopConditionalExpressionAst::~LoopConditionalExpressionAst() = default;

auto spp::asts::LoopConditionalExpressionAst::PosStart() const -> std::size_t {
  // Use the "loop" token.
  return TokLoop->PosStart();
}

auto spp::asts::LoopConditionalExpressionAst::PosEnd() const -> std::size_t {
  // Use the condition.
  return Cond->PosEnd();
}

auto spp::asts::LoopConditionalExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto cloned = MakeUnique<LoopConditionalExpressionAst>(
    AstClone(TokLoop),
    AstClone(Cond),
    AstClone(Body),
    AstClone(ElseBlock));
  cloned->ValueDiscarded = ValueDiscarded;
  return cloned;
}

auto spp::asts::LoopConditionalExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokLoop).append(" ");
  SPP_STRING_APPEND(Cond).append(" ");
  SPP_STRING_APPEND(Body).append("\n");
  SPP_STRING_APPEND(ElseBlock);
  SPP_STRING_END;
}

auto spp::asts::LoopConditionalExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Create the loop scope.
  auto scope_name = ScopeBlockName::FromParts(
    "loop-cond-expr", {}, PosStart());
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);

  // Analyse the condition expression.
  Cond->Stage7_AnalyseSemantics(sm, meta);
  common_errors::RequirePrimary(*Cond, sm);

  common_errors::RequireBool(*Cond, "loop", sm, meta);

  // The loop's "exit"s, and its "else" once there is one, agree on
  // one type as a "case"'s branches do: onto what the loop is
  // assigned to, if anything ("type_join::TypeJoin").
  auto join = type_join::TypeJoin(
    meta.AssignmentTargetType, FromPtr(sm.CurrentScope), FromPtr(meta.AssignmentTarget.get()));

  // Set the loop level information into the "meta" object.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.EnclosingLoops.emplace_back(this, &join);

    // The body never yields the loop's value ("exit" does), so
    // it is not what the loop is being assigned to - as its
    // code generation already treats it.
    meta.ClearAssignmentTarget();

    // What the condition bound where it is true holds in the body.
    expr_utils::MarkValueDiscarded(*Body);
    Body->SetBoundOnEntry(expr_utils::BoundWhenTrue(*Cond, meta));
    Body->Stage7_AnalyseSemantics(sm, meta);
  }

  // A block leaves its final statement's value to whoever wrote
  // the block, and the loop takes none: an iteration's value is
  // discarded, as every other statement's is.
  if (not Body->Members.empty()) { expr_utils::DiscardValue(*Body, Body->Members.size() - 1, sm, meta); }

  // Analyse the else block if it exists: the loop's value when the
  // condition ends it, so one more value for a loop with "exit"s.
  // A loop with none is "Void", which the "else" must be too.
  if (ElseBlock != nullptr) {
    ElseBlock->Stage7_AnalyseSemantics(sm, meta);
    if (not join.Empty()) {
      auto const *const final_member = ElseBlock->Body->FinalMember();
      join.Give(
        final_member != nullptr ? *static_cast<Ast const*>(final_member) : *static_cast<Ast const*>(ElseBlock.get()),
        ElseBlock->InferType(sm, meta), *sm.CurrentScope, ElseBlock->Diverges(sm, meta));
    }
  }
  auto const &agreed = meta.Facts->Exits.Set(*this, join.Solve());
  join.InstantiateFnValues(agreed, sm, meta);

  // An "exit" is only given a value to hand it to whatever takes the
  // loop's, so one in a loop nothing takes the value of is a mistake.
  // An iterable loop is the one written: this has no "loop" of its own.
  auto const *const iterable = _IterableSource(meta);
  auto const &written = iterable != nullptr ? *static_cast<Ast const*>(iterable) : *static_cast<Ast const*>(this);
  const auto gives_value = agreed.GivesValue(*sm.CurrentScope);
  RaiseIf<SppLoopUnusedValueError>(ValueDiscarded and gives_value, ERR_ARGS(written, *agreed.FirstSite));

  // A condition other than "true" can end the loop without an
  // "exit", and then the "else" is its value: one with a value from
  // its "exit"s needs one (as a "case" does), and one with none is
  // "Void", which its "else" must be too.
  if (_CondIsTrue()) { return; }
  if (ElseBlock == nullptr) {
    RaiseIf<SppLoopMissingElseError>(gives_value, ERR_ARGS(written, *agreed.FirstSite));
  }
  else if (agreed.Type == nullptr) {
    const auto void_type = generate::common_types_precompiled::VoidAt(PosStart());
    const auto else_type = ElseBlock->InferType(sm, meta);
    RaiseIf<SppTypeMismatchError>(
      not type_compare::Assignable(
        TypeRef::Of(*void_type, *sm.CurrentScope), TypeRef::Of(*else_type, *sm.CurrentScope),
        *sm.CurrentScope, *sm.CurrentScope),
      ERR_ARGS(*this, *void_type, *ElseBlock->Body->FinalMember(), *else_type));
  }
}

auto spp::asts::LoopConditionalExpressionAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using memory_state::MemoryState;
  using memory_state::ScopeSnapshot;

  const auto _scope_guard = sm.Enter(*this);

  // What the condition binds is the iteration's own, never an
  // outer symbol the loop's head is over: an enclosing loop's
  // earlier pass may have left a state for it.
  drop_utils::ForgetIterationBindings(*sm.CurrentScope);

  mem_utils::ValidateSymbolMemory(*Cond, *TokLoop, sm, meta);

  // What lives outside the loop, the symbols its head is over and
  // whose states are joined after it: those visible at it, and every
  // one the body's flow had touched by then.
  const auto outer_syms = memory_state::JoinedSymbols(*sm.CurrentScope);

  // This loop's frame in the body's flow, by position: a loop
  // nested in the body pushes its own after it.
  auto &flow = *memory_state::FlowOf(*sm.CurrentScope);
  const auto frame_at = flow.Loops.size();
  flow.Loops.push_back(
    {.FirstBuild = flow.InBuilds.size(), .FirstValue = flow.Values.size(), .FirstCall = flow.Calls.size(),
     .Value = meta.Value});

  // One pass over the condition and body: one iteration, from the
  // state the symbols are in now. The "skip"s and "exit"s it meets
  // are its own: a later pass begins from more than this one did,
  // so its edges stand for this one's.
  // The condition's "is" bindings are the iteration's: each
  // iteration binds them afresh, so they have to be dead by its
  // end (the body's end here, a "skip" where it is). A temporary
  // the condition made is not: the condition consumes it, or the
  // loop ends with it.
  // The condition's temporaries live through the body (its "is"
  // bindings view them), so they end with the iteration; when the
  // condition ends the loop instead, what it left them holding is
  // dropped there (none of what a logical operator's right operand
  // made, ended there: "flag and next() is Some(v)").
  // An "exit" or "skip" here aimed at an enclosing loop ("exit exit",
  // "exit skip") files itself in that loop's frame, on every pass over
  // this body: each pass begins from the frames as this loop found
  // them, so only the last (settled) pass's stand.
  auto marks = Vec<Pair<std::size_t, std::size_t>>();
  for (auto const &frame : flow.Loops) { marks.emplace_back(frame.Skips.size(), frame.Exits.size()); }
  auto held_at_cond_end = Vec<drop_utils::OwnedValue>();
  auto drops = body_facts::LoopDrops();
  const auto body_diverges = Body->Diverges(sm, meta);
  const auto run_iteration = [&] {
    for (auto i = 0uz; i <= frame_at; ++i) {
      flow.Loops[i].Skips.resize(marks[i].first);
      flow.Loops[i].Exits.resize(marks[i].second);
    }
    drop_utils::ForgetIterationBindings(*sm.CurrentScope);
    const auto iteration = drop_utils::TemporaryRegion(*sm.CurrentScope);
    LogicalExpressionAst::MarkCondition(*Cond, meta);
    Cond->Stage8_CheckMemory(sm, meta);
    held_at_cond_end = iteration.Held(*TokLoop, sm, meta, LogicalExpressionAst::HeldWhenTrue(*Cond, meta));
    Body->Stage8_CheckMemory(sm, meta);
    if (not body_diverges) {
      auto const &end = Body->TokR != nullptr ? static_cast<Ast const&>(*Body->TokR) : static_cast<Ast const&>(*Body);
      drops.CondTemporaries = iteration.End(end, sm, meta);
    }
  };

  // The state the loop was entered with, for each outer symbol, and
  // the loans held then: where the first iteration begins, and the
  // condition can end the loop before any.
  using HeadStates = Vec<Pair<VariableSymbol*, MemoryState>>;
  const auto entry_snapshot = memory_state::SnapshotSymbols(outer_syms, *sm.CurrentScope);
  auto entry = HeadStates();
  for (auto *const sym : outer_syms) { entry.emplace_back(sym, memory_state::StateIn(entry_snapshot, *sym)); }

  // The ways back round a pass left, into the next iteration: the
  // body's end (the state now; not if it never finishes: it always
  // leaves by "exit" or "ret", or is "!") and each "skip".
  const auto ways_back = [&] {
    auto out = Vec<drop_utils::JoinPath>();
    if (not body_diverges) { out.push_back({nullptr, Body.get(), Body.get()}); }
    for (auto const &skip : flow.Loops[frame_at].Skips) {
      out.push_back({&skip.State, const_cast<Ast*>(skip.At), skip.At});
    }
    return out;
  };
  run_iteration();

  // Every later iteration begins from one of the ways back round, as
  // a pass over the body leaves them: the body's end (unless it never
  // finishes: it always leaves by "exit" or "ret", or is "!") and each
  // "skip". The second iteration's head ("back") is what the first pass
  // left on them, joined; each later pass joins in what it leaves, so
  // the head only grows more uncertain, and each pass checks the body
  // against any number of iterations before it. It settles when a pass
  // adds nothing, the first included: a head the shape of the entry
  // would start a second pass exactly as the first began, so it can
  // only repeat it. A pass that does not settle makes some outer symbol's
  // state or the loans more uncertain, and each can become so only a
  // few times, so the bound is a compiler bug's, not a program's.
  auto back = Opt<HeadStates>();
  auto back_loans = loan_utils::LoanSet();
  if (not body_diverges or not flow.Loops[frame_at].Skips.empty()) {
    const auto max_passes = 8 * (outer_syms.size() + 1);
    for (auto pass = 1uz;; ++pass) {
      if (pass > max_passes) {
        Ice(*this, *sm.CurrentScope, std::format("loop memory state still changing after {} passes", max_passes));
      }

      const auto edges = ways_back();
      if (edges.empty()) { break; }

      // Joined into the head so far: the entry's, after the first pass.
      // An iteration after the first begins where every way into the
      // head meets, the entry's states included: a value one way holds
      // and another does not is dropped on the way holding it (below),
      // so it is held on none. Its loans are not: only the body's end
      // and the "skip"s lead into a later iteration (the condition's
      // end joins the entry's loans in separately).
      auto next = back.value_or(entry);
      for (auto i = 0uz; i < next.size(); ++i) {
        auto *const sym = next[i].first;
        auto states = Vec<Pair<MemoryState, Ast*>>();
        states.emplace_back(next[i].second, back.has_value() ? edges[0].At : TokLoop.get());
        for (auto const &edge : edges) { states.emplace_back(drop_utils::StateOnPath(edge, *sym, *sm.CurrentScope), edge.At); }
        next[i].second = memory_state::JoinAll(std::move(states), *sym, *sm.CurrentScope);
      }
      auto next_loans = drop_utils::JoinedPathLoans(
        edges, *sm.CurrentScope, FromPtr(back.has_value() ? &back_loans : nullptr), FromPtr(edges[0].At));

      auto const &prior = back.has_value() ? *back : entry;
      auto const &prior_loans = back.has_value() ? back_loans : entry_snapshot.Loans;
      const auto settled = loan_utils::SameLoans(next_loans, prior_loans) and genex::all_of(
        genex::views::zip(prior, next), [](auto const &x) {
          return memory_state::SameShape(get<0>(x).second, get<1>(x).second);
        });
      if (settled) {
        if (not back.has_value()) {
          back = std::move(next);
          back_loans = std::move(next_loans);
        }
        break;
      }

      // Begin the next iteration from the joined head.
      back = std::move(next);
      back_loans = std::move(next_loans);
      for (auto const &[sym, state] : *back) { memory_state::StateOf(*sm.CurrentScope, *sym) = state; }
      memory_state::LoansOf(*sm.CurrentScope) = back_loans;
      run_iteration();
    }
  }

  // The head's join: what the entry, the body's end and each "skip"
  // hold that another way in does not is dropped on that way.
  if (back.has_value()) {
    auto head_paths = Vec<drop_utils::JoinPath>{{&entry_snapshot, TokLoop.get(), TokLoop.get()}};
    head_paths.append_range(ways_back());
    auto head_drops = drop_utils::JoinPaths(
      outer_syms, head_paths, drop_utils::OwnersAround(*sm.CurrentScope, meta), sm, meta);
    drops.Entry = std::move(head_drops[0]);
    auto next_drops = 1uz;
    if (not body_diverges) { drops.BackEdge = std::move(head_drops[next_drops++]); }
    for (auto const &skip : flow.Loops[frame_at].Skips) {
      drop_utils::AddDrops(meta.Facts->Jumps.Edit(*skip.Stmt).AfterJump, std::move(head_drops[next_drops++]));
    }
  }

  const auto frame = std::move(flow.Loops[frame_at]);
  flow.Loops.pop_back();

  // A condition other than "true" can end the loop, at its head: the
  // state any iteration (or none) begins with, the entry joined with
  // the settled head of the later ones. An "else" block runs from
  // there.
  const auto cond_can_end = not _CondIsTrue();
  if (cond_can_end) {
    for (auto i = 0uz; i < entry.size(); ++i) {
      auto *const sym = entry[i].first;
      auto states = Vec<Pair<MemoryState, Ast*>>();
      states.emplace_back(entry[i].second, TokLoop.get());
      if (back.has_value()) { states.emplace_back((*back)[i].second, Body.get()); }
      memory_state::StateOf(*sm.CurrentScope, *sym) = memory_state::JoinAll(std::move(states), *sym, *sm.CurrentScope);
    }
    auto loans = entry_snapshot.Loans;
    if (back.has_value()) { loan_utils::JoinLoans(loans, back_loans, *TokLoop, *Body); }
    memory_state::LoansOf(*sm.CurrentScope) = std::move(loans);
  }

  // What the condition held only where it was true is not held on the
  // path where it ended the loop.
  if (cond_can_end) {
    for (auto *const sym : LogicalExpressionAst::HeldWhenTrue(*Cond, meta)) {
      memory_state::StateOf(*sm.CurrentScope, *sym).MovedBy(*TokLoop);
    }
  }

  // Check the else block if it exists.
  if (ElseBlock != nullptr) {
    ElseBlock->Stage8_CheckMemory(sm, meta);
  }

  drops.BadCond = _JoinExits(frame.Exits, outer_syms, cond_can_end, std::move(held_at_cond_end), sm, meta);
  meta.Facts->Loops.Set(*this, std::move(drops));
}

auto spp::asts::LoopConditionalExpressionAst::_IterableSource(
  CompilerMetaData const &meta) const -> LoopIterableExpressionAst const* {
  const auto from = meta.Facts->SourceOf(*this);
  return from.has_value() ? from->To<LoopIterableExpressionAst>() : nullptr;
}

auto spp::asts::LoopConditionalExpressionAst::_JoinExits(
  Vec<analyse::utils::memory_state::LoopEdge> const &exits, Vec<VariableSymbol*> const &outer_syms,
  const bool cond_can_end, Vec<analyse::utils::drop_utils::OwnedValue> &&held_at_cond_end, ScopeManager &sm,
  CompilerMetaData &meta) const -> Vec<analyse::utils::drop_utils::OwnedValue> {
  IMPORT_UTILS;
  // The state after the loop is the merge of every path out of
  // it, as for the branches of a "case": the head, where the
  // condition ends it (through the "else" block, whose end then
  // stands for it; the state now), and every "exit", with the state
  // it was reached in (having released what the scopes it left held).
  // A value of a scope around the loop held on only some of them is
  // dropped on each path still holding it, at its end.
  auto paths = Vec<drop_utils::JoinPath>();
  if (cond_can_end) {
    auto *const through = ElseBlock != nullptr ? static_cast<Ast*>(ElseBlock.get()) : TokLoop.get();
    paths.push_back({nullptr, through, through});
  }
  for (auto const &exit_edge : exits) {
    paths.push_back({&exit_edge.State, const_cast<Ast*>(exit_edge.At), exit_edge.At});
  }

  // A loop nothing leaves ("loop true { }") has no state after it.
  if (paths.empty()) { return {}; }
  const auto owners = drop_utils::OwnersAround(*sm.CurrentScope, meta);
  auto path_drops = drop_utils::JoinPaths(outer_syms, paths, owners, sm, meta);
  memory_state::LoansOf(*sm.CurrentScope) = drop_utils::JoinedPathLoans(paths, *sm.CurrentScope);

  // An iterable loop's iterator, the first of its hidden "let"s, ends
  // with the loop: it is dropped on every way out, whatever else each
  // path holds, and is gone after it, with the loans it holds. A "ret"
  // or an "exit" past this loop drops it with the scope it is in.
  auto const *const iterable = _IterableSource(meta);
  auto *const ends_with_loop = iterable != nullptr
    ? sm.CurrentScope->FindVarSymbol(FromPtr(
      meta.Facts->Lowered.Of(*iterable).First.front()->Var->ExtractName().get()))
    : nullptr;
  if (ends_with_loop != nullptr) {
    if (const auto owner = owners.find(ends_with_loop); owner != owners.end()) {
      drop_utils::DropOnEveryPath(*ends_with_loop, *owner->second, paths, path_drops, sm, meta);
      for (auto &drops : path_drops) { drop_utils::SortNewestFirst(drops); }
    }
    memory_state::StateOf(*sm.CurrentScope, *ends_with_loop).MovedBy(*TokLoop);
    loan_utils::ReleaseLoans(memory_state::LoansOf(*sm.CurrentScope), *ends_with_loop);
  }

  // The condition that ended the loop matched no "is": its
  // temporaries (not its bindings) still hold what it left them, a
  // failed match's value included. Each "exit" drops its own.
  const auto first_exit = cond_can_end ? 1uz : 0uz;
  auto bad_cond = cond_can_end ? std::move(path_drops[0]) : Vec<drop_utils::OwnedValue>();
  if (cond_can_end) { drop_utils::AddDrops(bad_cond, std::move(held_at_cond_end)); }
  for (auto const &[i, exit_edge] : exits | genex::views::enumerate) {
    drop_utils::AddDrops(meta.Facts->Jumps.Edit(*exit_edge.Stmt).AfterJump, std::move(path_drops[first_exit + i]));
  }
  return bad_cond;
}

auto spp::asts::LoopConditionalExpressionAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS;

  const auto _scope_guard = sm.Enter(*this);

  // Determine if this loop will be yielding an expression.
  // A "Void" loop (used as a statement) and a "Never" loop
  // ("loop true" with no "exit"s) have no value to merge,
  // so no phi node. Any other loop yields its value wherever
  // it stands, not only under an assignment target: a value
  // that is produced must be used, and "f(loop .. { exit 5 })"
  // passes it straight to a call - which, without the phi,
  // left the "exit" nothing to feed and crashed the compiler.
  const auto ret_ref = InferTypeRef(sm, meta);
  const auto is_expr = not type_predicates::IsTypeVoid(
    ret_ref, *sm.CurrentScope) and not ret_ref.IsNever;

  // Create the key required blocks: the condition entry
  // point, the body entry point, and the end of the loop
  // ie where to go once the loop is done.
  const auto func = ctx.Builder.GetInsertBlock()->getParent();
  const auto loop_cond_bb = llvm::BasicBlock::Create(*ctx.Context, "loop.cond", func);
  const auto loop_body_bb = llvm::BasicBlock::Create(*ctx.Context, "loop.body", func);
  const auto loop_end_bb = llvm::BasicBlock::Create(*ctx.Context, "loop.end", func);

  // The "else" block runs whenever the condition ends the loop,
  // however many iterations it took first: it is the loop's value
  // when no "exit" gives one. Without one (or drops to run on
  // that path first, "BadCond"), the condition ends the
  // loop at its end block.
  auto const &drops = meta.Facts->Loops.Of(*this);
  const auto loop_else_bb = ElseBlock != nullptr or not drops.BadCond.empty()
    ? llvm::BasicBlock::Create(*ctx.Context, "loop.else", func)
    : loop_end_bb;
  codegen::EmitOuterDrops(drops.Entry, *this, sm, meta, ctx);
  ctx.Builder.CreateBr(loop_cond_bb);

  // The phi merges the value yielded by the "else" block
  // with the values yielded by every "exit" statement.
  auto phi = static_cast<llvm::PHINode*>(nullptr);
  if (is_expr) {
    ctx.Builder.SetInsertPoint(loop_end_bb);
    const auto llvm_phi_type = codegen::GetLlvmTypeOf(
      ret_ref, ctx);
    phi = ctx.Builder.CreatePHI(
      llvm_phi_type, 2U, "loop.phi");
  }

  // Register this loop so that nested "exit"/"skip" statements
  // can branch to the correct blocks. The stack is ordered
  // outermost-first, so "exit exit" pops 2 frames off the back
  // to find its target.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.LlvmLoopStack.emplace_back(
      loop_cond_bb, loop_end_bb, phi, sm.CurrentScope,
      phi != nullptr ? MakeShared<TypeRef>(ret_ref) : nullptr, codegen::TemporaryDepth(ctx));

    // Generate the condition. This block is branched back to
    // at the end of every iteration, so the condition is
    // re-evaluated each time round.
    // The temporaries the condition makes ("loop f(&mk())") are its own: each evaluation drops them once its
    // value is made, before either way out.
    ctx.Builder.SetInsertPoint(loop_cond_bb);
    const auto cond_temporaries = codegen::TemporaryDepth(ctx);
    const auto llvm_cond = Cond->Stage11_CodeGen(sm, meta, ctx);
    codegen::EndTemporaryRegion(cond_temporaries, *sm.CurrentScope, {}, *Cond, sm, meta, ctx);
    const auto cond_end_bb = ctx.Builder.GetInsertBlock();
    ctx.Builder.CreateCondBr(llvm_cond, loop_body_bb, loop_else_bb);

    // Generate the loop body block. The body itself never yields
    // the loop's value (only "exit" does), so the assignment
    // target is cleared to stop the final body statement being
    // treated as a yielded value.
    ctx.Builder.SetInsertPoint(loop_body_bb);
    {
      const auto _meta_guard = MetaGuard(meta);
      meta.AssignmentTarget = nullptr;
      meta.LlvmAssignmentTarget = nullptr;
      Body->Stage11_CodeGen(sm, meta, ctx);
    }
    codegen::EmitOwnedDrops(*sm.CurrentScope, drops.CondTemporaries, *this, sm, meta, ctx);
    codegen::EmitOuterDrops(drops.BackEdge, *this, sm, meta, ctx);
    if (not ctx.Builder.GetInsertBlock()->hasTerminator()) {
      ctx.Builder.CreateBr(loop_cond_bb);
    }

    if (loop_else_bb != loop_end_bb) {
      // The condition ended the loop: the else block gives its
      // value, and the loop is left, so what its own scope
      // deferred runs.
      ctx.Builder.SetInsertPoint(loop_else_bb);
      auto else_val = ElseBlock != nullptr ? ElseBlock->Stage11_CodeGen(sm, meta, ctx) : nullptr;
      if (phi != nullptr and ElseBlock != nullptr) {
        else_val = codegen::CoerceToSlot(
          else_val, ret_ref, ElseBlock->InferTypeRef(sm, meta), sm, "loop.else.coerce", ctx);
      }
      codegen::EmitScopeExit(*sm.CurrentScope->Parent, sm, meta, ctx);
      codegen::EmitOuterDrops(drops.BadCond, *this, sm, meta, ctx);
      const auto else_end_bb = ctx.Builder.GetInsertBlock();
      if (not else_end_bb->hasTerminator()) {
        if (phi != nullptr) {
          phi->addIncoming(else_val != nullptr ? else_val : llvm::UndefValue::get(phi->getType()), else_end_bb);
        }
        ctx.Builder.CreateBr(loop_end_bb);
      }
    }
    else {
      // The failing condition targets the end block directly. A loop with a value and no "else" is E117 unless its
      // condition is "true", so the edge is never taken; the phi still needs a value for it.
      if (phi != nullptr) { phi->addIncoming(llvm::UndefValue::get(phi->getType()), cond_end_bb); }
    }
  }
  ctx.Builder.SetInsertPoint(loop_end_bb);
  return phi;
}

auto spp::asts::LoopConditionalExpressionAst::_CondIsTrue() const -> bool {
  const auto cond_bool = Cond->To<BooleanLiteralAst>();
  return cond_bool != nullptr and cond_bool->CppVal();
}

auto spp::asts::LoopConditionalExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  IMPORT_UTILS;
  using generate::common_types_precompiled::NeverAt;

  // The condition can end the loop with no "else" to give a value,
  // so it has none (stage 7), whatever its "exit"s do.
  if (not _CondIsTrue() and ElseBlock == nullptr) {
    return generate::common_types_precompiled::VoidAt(PosStart());
  }

  // A "loop true" with no exit statements returns "Never".
  const auto agreed = meta.Facts->Exits.Find(*this);
  const auto has_exits = agreed.has_value() and agreed->Type != nullptr;
  return _CondIsTrue() and not has_exits ? NeverAt(PosStart()) : LoopExpressionAst::InferType(sm, meta);
}

SPP_MOD_END
