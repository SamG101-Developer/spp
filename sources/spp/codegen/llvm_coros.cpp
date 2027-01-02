module spp.codegen.llvm_coros;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_target;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.utils.ice;
import std;

namespace spp::codegen {
  namespace {
    enum class StateField : unsigned {
      YIELD_SLOT = 0,
      SEND_SLOT = 1,
    };
  }

  /// A slot's storage: its own type, or an "i64" cell for a type with no size
  /// (a "Void" yield or send).
  static auto SlotStorageType(
    llvm::Type *slot_type,
    LlvmCtx const &ctx)
    -> llvm::Type*;

  /// The struct a generator yields and receives through (the coroutine's
  /// "promise"): one field per direction, in the type that direction carries.
  static auto StateTypeOf(
    llvm::Type *yield_type, llvm::Type *send_type,
    LlvmCtx const &ctx)
    -> llvm::StructType*;

  /// The alignment a coroutine frame and its promise are built to. One constant
  /// rather than one per call site, because "llvm.coro.id" and every
  /// "llvm.coro.promise" reading that frame back have to agree on it.
  static auto FrameAlign(
    LlvmCtx const &ctx)
    -> llvm::Value*;

  /// The address of the yield or the send slot of a generator's state.
  static auto SlotPtr(
    llvm::Value *state, llvm::Type *state_type, StateField field, llvm::Twine const &name,
    LlvmCtx &ctx)
    -> llvm::Value*;

  /// The words of the buffer a caller gives a "GenOnce" frame: a frame that
  /// needs more is allocated ("OnceAllocFn"). Indexing frames need two.
  constexpr auto kOnceBufferWords = 4u;

  /// The caller's record of one "GenOnce" call: the continuation, the buffer
  /// its frame is built in, and what it yielded ("yield_type"). Kept apart
  /// from the buffer, which the ramp and continuation are handed, the record
  /// never escapes: once promoted, the continuation is a constant to call.
  static auto OnceRecordType(
    llvm::Type *yield_type,
    LlvmCtx const &ctx)
    -> llvm::StructType*;

  /// The allocator "retcon.once" calls for a frame its buffer cannot hold
  /// ("i32" size), over "sppc_malloc".
  static auto OnceAllocFn(
    LlvmCtx &ctx)
    -> llvm::Function*;

  /// Emit a suspension point, and leave the builder inserting into the block
  /// that control returns to, when the coroutine is resumed from it.
  static auto EmitSuspend(
    bool is_final, llvm::BasicBlock *parked_bb, llvm::BasicBlock *cleanup_bb,
    llvm::Twine const &suspend_name, llvm::Twine const &resume_name,
    LlvmCtx &ctx)
    -> llvm::BasicBlock*;
}

auto spp::codegen::SlotStorageType(
  llvm::Type *const slot_type,
  LlvmCtx const &ctx)
  -> llvm::Type* {
  return slot_type != nullptr and slot_type->isSized()
    ? slot_type
    : llvm::IntegerType::getInt64Ty(*ctx.Context);
}

auto spp::codegen::StateTypeOf(
  llvm::Type *const yield_type,
  llvm::Type *const send_type,
  LlvmCtx const &ctx)
  -> llvm::StructType* {
  return llvm::StructType::get(
    *ctx.Context,
    {SlotStorageType(yield_type, ctx), SlotStorageType(send_type, ctx)});
}

auto spp::codegen::FrameAlign(
  LlvmCtx const &ctx)
  -> llvm::Value* {
  return llvm::ConstantInt::get(llvm::Type::getInt32Ty(*ctx.Context), alignof(std::max_align_t));
}

auto spp::codegen::SlotPtr(
  llvm::Value *const state,
  llvm::Type *const state_type,
  const StateField field,
  llvm::Twine const &name,
  LlvmCtx &ctx)
  -> llvm::Value* {
  return ctx.Builder.CreateStructGEP(state_type, state, std::to_underlying(field), name);
}

auto spp::codegen::OnceRecordType(
  llvm::Type *const yield_type,
  LlvmCtx const &ctx)
  -> llvm::StructType* {
  const auto ptr_ty = llvm::PointerType::get(*ctx.Context, 0);
  return llvm::StructType::get(*ctx.Context, {ptr_ty, ptr_ty, yield_type});
}

auto spp::codegen::OnceAllocFn(
  LlvmCtx &ctx)
  -> llvm::Function* {
  constexpr auto name = "spp.once.alloc";
  if (const auto existing = ctx.Module->getFunction(name); existing != nullptr) { return existing; }
  const auto fn_ty = llvm::FunctionType::get(ctx.Builder.getPtrTy(), {ctx.Builder.getInt32Ty()}, false);
  const auto fn = llvm::Function::Create(fn_ty, llvm::Function::LinkOnceODRLinkage, name, ctx.Module.get());
  fn->setVisibility(llvm::GlobalValue::HiddenVisibility);
  fn->addFnAttr(llvm::Attribute::NoUnwind);
  auto builder = llvm::IRBuilder<>(llvm::BasicBlock::Create(*ctx.Context, "entry", fn));
  const auto size = builder.CreateZExt(fn->getArg(0), TargetSizeType(*ctx.Context), "once.alloc.size");
  builder.CreateRet(builder.CreateCall(SppcMallocFn(ctx), {size}, "once.alloc.mem"));
  return fn;
}

auto spp::codegen::EmitSuspend(
  const bool is_final,
  llvm::BasicBlock *const parked_bb,
  llvm::BasicBlock *const cleanup_bb,
  llvm::Twine const &suspend_name,
  llvm::Twine const &resume_name,
  LlvmCtx &ctx)
  -> llvm::BasicBlock* {
  const auto suspend_res = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_suspend, {},
    {llvm::ConstantTokenNone::get(*ctx.Context), ctx.Builder.getInt1(is_final)}, {}, suspend_name);

  const auto i8_ty = llvm::Type::getInt8Ty(*ctx.Context);
  const auto resume_bb = llvm::BasicBlock::Create(
    *ctx.Context, resume_name, ctx.Builder.GetInsertBlock()->getParent());

  const auto suspend_switch = ctx.Builder.CreateSwitch(suspend_res, parked_bb, 2);
  suspend_switch->addCase(llvm::ConstantInt::get(i8_ty, 0), resume_bb);
  suspend_switch->addCase(llvm::ConstantInt::get(i8_ty, 1), cleanup_bb);

  ctx.Builder.SetInsertPoint(resume_bb);
  return resume_bb;
}

auto spp::codegen::EmitGenPrologue(
  llvm::Function &fn,
  llvm::Type *const yield_type,
  llvm::Type *const send_type,
  LlvmCtx &ctx)
  -> Shared<LlvmGenerator> {
  fn.setPresplitCoroutine();
  const auto entry_bb = ctx.Builder.GetInsertBlock();

  // Firstly, emit the llvm coroutine intrinsics for the
  // coroutine id, size and begin. These form the "boot"
  // instructions for the coroutine.
  const auto llvm_size_ty = TargetSizeType(*ctx.Context);
  const auto llvm_ptr_ty = ctx.Builder.getPtrTy();
  const auto llvm_coro_align = FrameAlign(ctx);

  // The generator environment holding the yield and send
  // slots, which "gen" and "res" load/store/GEP through.
  const auto llvm_gen_state_ty = StateTypeOf(yield_type, send_type, ctx);
  const auto llvm_gen_state = ctx.Builder.CreateAlloca(
    llvm_gen_state_ty, nullptr, "coro.gen.state");
  // The same alignment "FrameAlign" reports, because
  // "llvm.coro.promise" reads the promise back out of the
  // frame on that assumption.
  llvm_gen_state->setAlignment(llvm::Align(alignof(std::max_align_t)));

  // "llvm.coro.id" is "[token] (i32, ptr, ptr, ptr)". The
  // third operand is the coroutine's own address, which is
  // what identifies this coroutine to the elision pass: given
  // it, "CoroElide" can recognise a frame whose lifetime is
  // contained in its caller and place it in the caller's stack
  // frame instead of allocating one. Passing null there leaves
  // every frame on the heap. The fourth (fnaddrs) is filled in
  // by "CoroSplit" once the resume and destroy functions exist,
  // so it stays a null constant here.
  const auto llvm_null_ptr = llvm::ConstantPointerNull::get(llvm_ptr_ty);
  const auto coro_id = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_id, {}, {llvm_coro_align, llvm_gen_state, &fn, llvm_null_ptr}, {},
    "coro.id");

  // Guard the frame allocation with "llvm.coro.alloc".
  const auto coro_need_alloc = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_alloc, {}, {coro_id}, {}, "coro.need.alloc");

  const auto dyn_alloc_bb = llvm::BasicBlock::Create(
    *ctx.Context, "coro.dyn.alloc", &fn);
  const auto begin_bb = llvm::BasicBlock::Create(
    *ctx.Context, "coro.begin.block", &fn);
  ctx.Builder.CreateCondBr(coro_need_alloc, dyn_alloc_bb, begin_bb);

  // The size is only known once the frame has been laid out,
  // which is why it is an intrinsic and not a constant here.
  // The frame comes from the runtime's allocator, not the S++
  // allocator types. Todo: stack-only coroutine frames?
  ctx.Builder.SetInsertPoint(dyn_alloc_bb);
  const auto coro_size = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_size, {llvm_size_ty}, {}, {}, "coro.size");
  const auto coro_alloc_mem = ctx.Builder.CreateCall(
    SppcMallocFn(ctx), {coro_size}, "coro.alloc.mem");
  ctx.Builder.CreateBr(begin_bb);

  // Null on the non-allocating edge: that is what tells llvm the
  // frame was provided rather than allocated, and is the value
  // that survives when the frame is elided into the caller.
  ctx.Builder.SetInsertPoint(begin_bb);
  const auto coro_mem = ctx.Builder.CreatePHI(
    llvm_ptr_ty, 2, "coro.frame.mem");
  coro_mem->addIncoming(llvm_null_ptr, entry_bb);
  coro_mem->addIncoming(coro_alloc_mem, dyn_alloc_bb);
  const auto coro_handle = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_begin, {}, {coro_id, coro_mem}, {}, "coro.begin");

  // Create the blocks that every suspend point branches to.
  // They are made up-front (detached, and inserted by the
  // epilogue) because a "gen" expression in the body needs
  // them as targets of its suspend switch long before the
  // epilogue gets to emit them.
  auto gen = MakeShared<LlvmGenerator>(coro_handle);
  gen->State = llvm_gen_state;
  gen->StateType = llvm_gen_state_ty;
  gen->CleanupBlock = llvm::BasicBlock::Create(*ctx.Context, "coro.cleanup");
  gen->SuspendBlock = llvm::BasicBlock::Create(*ctx.Context, "coro.suspend");
  gen->FinalBlock = llvm::BasicBlock::Create(*ctx.Context, "coro.final");
  gen->Id = coro_id;
  return gen;
}

auto spp::codegen::EmitGenStart(
  LlvmGenerator const &gen,
  const FuncRef<void()> destroy_edge,
  LlvmCtx &ctx)
  -> void {
  // Generators are lazy: calling a coroutine only builds its frame
  // (the parameters are already stored into it) and parks, and the
  // body starts on the first "res". Running on to the first "gen"
  // here instead made every generator a value ahead, so one fed by
  // I/O blocked producing the next value before the caller had even
  // seen this one.
  const auto initial_destroy_bb = llvm::BasicBlock::Create(
    *ctx.Context, "coro.initial.destroy", ctx.Builder.GetInsertBlock()->getParent());
  EmitSuspend(
    false, gen.SuspendBlock, initial_destroy_bb,
    "coro.initial.suspend",
    "coro.initial.resume", ctx);
  const auto body_start_bb = ctx.Builder.GetInsertBlock();

  ctx.Builder.SetInsertPoint(initial_destroy_bb);
  destroy_edge();
  ctx.Builder.SetInsertPoint(body_start_bb);
}

auto spp::codegen::EmitGenYield(
  LlvmGenerator const &gen,
  llvm::Value *const yield,
  const FuncRef<void()> destroy_edge,
  LlvmCtx &ctx)
  -> llvm::Value* {
  // Step 1: store the yielded value in the yield slot. The slot
  // layout is the promise's own, so the store cannot be wider
  // than the storage the frame reserved for it. A bare "gen"
  // yields Void, so there is nothing to store.
  if (yield != nullptr) {
    const auto llvm_yield_slot = SlotPtr(
      gen.State, gen.StateType, StateField::YIELD_SLOT, "gen.yield.slot", ctx);
    ctx.Builder.CreateStore(yield, llvm_yield_slot);
  }

  // Step 2: suspend, letting the caller use the yielded value.
  // Control comes back into the block this leaves the builder in.
  // Destroyed while parked here, the frame runs "destroy_edge".
  const auto parked_bb = ctx.Builder.GetInsertBlock();
  const auto destroy_bb = llvm::BasicBlock::Create(
    *ctx.Context, "gen.coro.destroy", parked_bb->getParent());
  ctx.Builder.SetInsertPoint(destroy_bb);
  destroy_edge();

  ctx.Builder.SetInsertPoint(parked_bb);
  EmitSuspend(
    false, gen.SuspendBlock, destroy_bb,
    "gen.coro.suspend", "gen.resume", ctx);

  // Step 3: what the resumer sent, the value of the "gen".
  const auto llvm_send_slot = SlotPtr(
    gen.State, gen.StateType, StateField::SEND_SLOT, "gen.send.slot", ctx);
  return ctx.Builder.CreateLoad(
    gen.StateType->getElementType(std::to_underlying(StateField::SEND_SLOT)), llvm_send_slot, "gen.send.value");
}

auto spp::codegen::EmitGenEpilogue(
  LlvmGenerator const &gen,
  const Opt<unsigned> handle_field,
  LlvmCtx &ctx)
  -> void {
  const auto llvm_func_target = ctx.Builder.GetInsertBlock()->getParent();
  const auto coro_id = gen.Id;
  const auto coro_handle = gen.Handle;
  const auto cleanup_bb = gen.CleanupBlock;
  const auto suspend_bb = gen.SuspendBlock;
  const auto final_bb = gen.FinalBlock;

  // Running off the end of the body is the coroutine completing,
  // and completing is a suspend like any other - marked final.
  // It has to be a suspend rather than a fall-through into cleanup,
  // because "llvm.coro.done" is what tells a consumer there is
  // nothing left to resume, and it only ever reads true of a
  // coroutine parked on a final suspend. Freeing the frame here
  // instead would leave the consumer asking a destroyed frame
  // whether it was finished. "ret" must set the current block as
  // as the final block.
  if (not ctx.Builder.GetInsertBlock()->hasTerminator()) {
    ctx.Builder.CreateBr(final_bb);
  }

  // A body with no way out - "loop true" over an unending "gen" -
  // never completes, so there is nothing to mark finished and
  // the block is dropped rather than left orphaned. A final
  // suspend sitting in unreachable code would still be collected
  // as this coroutine's, which is not something to hand the
  // coroutine passes. The block the suspend leaves the builder
  // in - the one a resume would return to - is unreachable
  // because nothing ever resumes a finished generator: "res"
  // tests "llvm.coro.done" and takes its exhausted edge before
  // it reaches the "llvm.coro.resume" on the other one. That is
  // why an exhausted generator keeps answering "GenDone" instead
  // of faulting, which is what a loop over a generator reads to
  // know it has ended. The frame stays allocated at this
  // suspend so that question stays answerable, and goes when
  // the generator itself is dropped.
  if (final_bb->hasNPredecessorsOrMore(1)) {
    final_bb->insertInto(llvm_func_target);
    ctx.Builder.SetInsertPoint(final_bb);
    EmitSuspend(
      true, suspend_bb, cleanup_bb,
      "coro.final.suspend",
      "coro.final.resume", ctx);
    ctx.Builder.CreateUnreachable();
  }
  else {
    delete final_bb;
  }

  // Cleanup: the destroy edge of every suspend switch, and where the frame is released. "llvm.coro.free" hands back
  // the pointer that "llvm.coro.begin" was given, or null when the frame was never allocated - elided into the
  // caller, in which case it goes away with the caller's own frame and there is nothing to free here. That is why
  // the free is guarded rather than unconditional.
  cleanup_bb->insertInto(llvm_func_target);
  ctx.Builder.SetInsertPoint(cleanup_bb);
  const auto coro_free_mem = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_free, {}, {coro_id, coro_handle}, {}, "coro.free.mem");
  const auto coro_was_alloced = ctx.Builder.CreateIsNotNull(
    coro_free_mem, "coro.was.alloced");

  const auto free_bb = llvm::BasicBlock::Create(*ctx.Context, "coro.free", llvm_func_target);
  ctx.Builder.CreateCondBr(coro_was_alloced, free_bb, suspend_bb);

  ctx.Builder.SetInsertPoint(free_bb);
  ctx.Builder.CreateCall(SppcFreeFn(ctx), {coro_free_mem});
  ctx.Builder.CreateBr(suspend_bb);

  // Final suspend: end the coroutine and return the handle. Like the cleanup block, this was created detached so a
  // "gen" in the body could name it as a suspend-switch target before it existed here, so it has to be attached
  // before anything is built into it - a parentless block has no module, and "CreateIntrinsic" needs one.
  suspend_bb->insertInto(llvm_func_target);
  ctx.Builder.SetInsertPoint(suspend_bb);
  ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_end, {},
    {coro_handle, ctx.Builder.getFalse(), llvm::ConstantTokenNone::get(*ctx.Context)});

  // "Gen"/"GenOnce" lower to the bare handle, so the coroutine hands it straight back. A class superimposing one of
  // them ("Iterator[T]") is a struct instead, carrying the handle in the fat-pointer field ahead of whatever it
  // declares of its own, so the handle is packed into that shape before it leaves the function - the caller unwraps
  // it again to drive the coroutine intrinsics.
  if (not handle_field.has_value()) {
    ctx.Builder.CreateRet(coro_handle);
    return;
  }
  const auto empty_ret_val = llvm::Constant::getNullValue(llvm_func_target->getReturnType());
  ctx.Builder.CreateRet(
    ctx.Builder.CreateInsertValue(
      empty_ret_val, coro_handle, {*handle_field},
      "coro.handle.wrap"));
}

auto spp::codegen::EmitGenResume(
  llvm::Value *const handle,
  analyse::scopes::TypeRef const &gen_ref,
  analyse::scopes::TypeRef const &res_ref,
  const Opt<FuncRef<llvm::Value*()>> send_value,
  asts::Ast const &at,
  analyse::scopes::ScopeManager &sm,
  LlvmCtx &ctx)
  -> llvm::Value* {
  using namespace analyse::utils;
  // A "GenOnce" has run to its "gen" already, its frame record holding what it yielded, and has no finished case.
  const auto yield_ref = marker_sups::GenYieldOf(gen_ref);
  const auto llvm_yield_ty = GetLlvmTypeOf(yield_ref, ctx);
  if (marker_sups::IsGenOnce(gen_ref, *sm.CurrentScope)) { return EmitOnceRead(handle, llvm_yield_ty, ctx); }

  const auto llvm_state = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_promise, {}, {handle, FrameAlign(ctx), ctx.Builder.getFalse()}, {},
    "gen.state");

  // The yielded value is read with the yield type's own layout, because that is what the "gen" expression stored
  // into the slot. Reading the slot's raw cell type instead would hand back eight bytes whatever the yield type is,
  // and storing those into a narrower binding writes past it.
  const auto send_ref = marker_sups::GenSendOf(gen_ref, *sm.CurrentScope);
  const auto llvm_send_ty = GetLlvmTypeOf(send_ref, ctx);
  const auto llvm_gen_state_ty = StateTypeOf(llvm_yield_ty, llvm_send_ty, ctx);

  // Step 1: what is sent (if anything) goes in the send slot. A
  // bare "res()" sends nothing, so there is simply no store to
  // make: there is no such thing as a void value to write into
  // the slot, and asking for one ("getNullValue" of a void type)
  // is itself invalid.
  if (send_value.has_value()) {
    const auto llvm_send_slot = SlotPtr(
      llvm_state, llvm_gen_state_ty, StateField::SEND_SLOT, "gen.send.slot", ctx);
    ctx.Builder.CreateStore((*send_value)(), llvm_send_slot);
  }

  const auto read_yielded_val = [&] {
    const auto llvm_yield_slot = SlotPtr(
      llvm_state, llvm_gen_state_ty, StateField::YIELD_SLOT, "gen.yield.slot", ctx);
    return ctx.Builder.CreateLoad(llvm_yield_ty, llvm_yield_slot, "gen.yield.value");
  };

  // Generators are lazy: creating one runs nothing, and each resumption runs the body on to its next "gen", so the
  // value is read after resuming, never before.
  const auto resume = [&] {
    const auto coro_resume = llvm::Intrinsic::getOrInsertDeclaration(
      ctx.Module.get(), llvm::Intrinsic::coro_resume);
    ctx.Builder.CreateCall(coro_resume, {handle}, CfiGenCallBundles(gen_ref, CoroEdge::Resume, ctx));
  };

  // A coroutine parked on its final suspend must not be resumed again, so completion is tested both before resuming
  // (finished last time) and after (finished this time); either way there is no value, and the answer is "GenDone".
  const auto llvm_func_target = ctx.Builder.GetInsertBlock()->getParent();
  const auto resume_bb = llvm::BasicBlock::Create(*ctx.Context, "gen.resume", llvm_func_target);
  const auto yielded_bb = llvm::BasicBlock::Create(*ctx.Context, "gen.yielded", llvm_func_target);
  const auto exhausted_bb = llvm::BasicBlock::Create(*ctx.Context, "gen.exhausted", llvm_func_target);
  const auto joined_bb = llvm::BasicBlock::Create(*ctx.Context, "gen.joined", llvm_func_target);
  const auto llvm_was_done = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_done, {}, {handle}, {}, "gen.was.done");
  ctx.Builder.CreateCondBr(llvm_was_done, exhausted_bb, resume_bb);

  ctx.Builder.SetInsertPoint(resume_bb);
  resume();
  const auto llvm_done = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_done, {}, {handle}, {}, "gen.done");
  ctx.Builder.CreateCondBr(llvm_done, exhausted_bb, yielded_bb);

  // The result type is "Yield or GenDone", so both edges
  // tag their way into it. A yield type that is itself a
  // variant ("Opt[Str]") is flattened into the result
  // rather than being one member of it, so it is re-tagged
  // member by member instead.
  const auto llvm_res_ty = GetLlvmTypeOf(res_ref, ctx);
  const auto done_type = asts::generate::common_types::GenDone(at.PosStart());
  const auto yield_tag = GetVariantIndexOfMember(res_ref, yield_ref, *sm.CurrentScope);
  const auto yield_is_variant = type_predicates::IsTypeVariant(yield_ref, *sm.CurrentScope);
  const auto done_tag = GetVariantIndexOfMember(
    res_ref, analyse::scopes::TypeRef::Of(*done_type, *sm.CurrentScope), *sm.CurrentScope);

  const auto bad_shape_msg = Str(
    "The result of a resumption is not the \"Yield or GenDone\" "
    "variant it has to be, so there is no discriminant "
    "to tag the yielded value or the finished case into");
  if (llvm_res_ty == nullptr or (not yield_tag.has_value() and not yield_is_variant) or not done_tag.has_value()) {
    Ice(at, *sm.CurrentScope, bad_shape_msg);
  }

  // Both edges write the one result slot, and the join loads it
  // once. A phi of the two whole variants instead hides a
  // reference payload from the optimiser as an integer, so a
  // loop over the generator can never reduce to a counted loop
  // and vectorise ("StoreVariant").
  const auto llvm_res_slot = LlvmEntryAlloca(llvm_res_ty, "gen.res.slot", ctx);

  // The resumption just made put this value in the slot.
  ctx.Builder.SetInsertPoint(yielded_bb);
  const auto llvm_yielded_val = read_yielded_val();
  if (yield_tag.has_value()) {
    StoreVariant(llvm_res_slot, llvm_yielded_val, llvm_res_ty, *yield_tag, "gen.some", ctx);
  }
  else {
    ctx.Builder.CreateStore(
      CoerceToSlot(llvm_yielded_val, res_ref, yield_ref, sm, "gen.some", ctx), llvm_res_slot);
  }
  ctx.Builder.CreateBr(joined_bb);

  ctx.Builder.SetInsertPoint(exhausted_bb);
  StoreVariant(llvm_res_slot, nullptr, llvm_res_ty, *done_tag, "gen.done", ctx);
  ctx.Builder.CreateBr(joined_bb);

  ctx.Builder.SetInsertPoint(joined_bb);
  return ctx.Builder.CreateLoad(llvm_res_ty, llvm_res_slot, "gen.res");
}

auto spp::codegen::EmitGenDestroy(
  llvm::Value *const handle,
  analyse::scopes::TypeRef const &gen_ref,
  analyse::scopes::ScopeManager const &sm,
  LlvmCtx &ctx)
  -> void {
  if (gen_ref.IsA(*asts::generate::common_types_precompiled::GEN_ONCE, *sm.CurrentScope)) {
    EmitOnceFinish(handle, ctx);
    return;
  }

  // A handle is null only if it was never assigned one; destroying that would fault.
  const auto func = ctx.Builder.GetInsertBlock()->getParent();
  const auto live_bb = llvm::BasicBlock::Create(*ctx.Context, "drop.gen.live", func);
  const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, "drop.gen.done", func);
  ctx.Builder.CreateCondBr(ctx.Builder.CreateIsNotNull(handle, "drop.gen.ok"), live_bb, done_bb);

  ctx.Builder.SetInsertPoint(live_bb);
  const auto coro_destroy = llvm::Intrinsic::getOrInsertDeclaration(
    ctx.Module.get(), llvm::Intrinsic::coro_destroy);
  ctx.Builder.CreateCall(coro_destroy, {handle}, CfiGenCallBundles(gen_ref, CoroEdge::Destroy, ctx));
  ctx.Builder.CreateBr(done_bb);
  ctx.Builder.SetInsertPoint(done_bb);
}

auto spp::codegen::OnceRampType(
  llvm::Type *const yield_type,
  LlvmCtx const &ctx)
  -> llvm::StructType* {
  return llvm::StructType::get(*ctx.Context, {llvm::PointerType::get(*ctx.Context, 0), yield_type});
}

auto spp::codegen::EmitOncePrologue(
  llvm::Function &fn,
  LlvmCtx &ctx)
  -> Shared<LlvmGenerator> {
  // The frame is built in the buffer the caller passes last, or allocated if
  // it does not fit. The continuation is "void (ptr buffer, i1 unwind)", typed
  // by a prototype that is never defined.
  fn.setPresplitCoroutine();
  StampCfiOnce(fn);
  const auto ptr_ty = ctx.Builder.getPtrTy();
  const auto proto_ty = llvm::FunctionType::get(
    ctx.Builder.getVoidTy(), {ptr_ty, ctx.Builder.getInt1Ty()}, false);
  const auto proto = llvm::cast<llvm::Function>(
    ctx.Module->getOrInsertFunction("spp.once.proto", proto_ty).getCallee());
  proto->addParamAttr(1, llvm::Attribute::ZExt);
  const auto coro_id = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_id_retcon_once, {},
    {ctx.Builder.getInt32(kOnceBufferWords * 8), ctx.Builder.getInt32(8), fn.getArg(fn.arg_size() - 1), proto,
      OnceAllocFn(ctx), SppcFreeFn(ctx)}, {},
    "once.id");
  const auto coro_handle = ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_begin, {}, {coro_id, llvm::ConstantPointerNull::get(ptr_ty)}, {}, "once.begin");

  auto gen = MakeShared<LlvmGenerator>(coro_handle);
  gen->State = nullptr;
  gen->CleanupBlock = nullptr;
  gen->SuspendBlock = nullptr;
  gen->FinalBlock = llvm::BasicBlock::Create(*ctx.Context, "once.final");
  gen->Id = coro_id;
  return gen;
}

auto spp::codegen::EmitOnceYield(
  LlvmGenerator const &,
  llvm::Value *const yield,
  LlvmCtx &ctx)
  -> void {
  // The caller never unwinds the frame, so the flag it resumes with is unread.
  const auto ramp_ty = llvm::cast<llvm::StructType>(ctx.Builder.GetInsertBlock()->getParent()->getReturnType());
  const auto yield_ty = ramp_ty->getElementType(1);
  const auto suspend = llvm::Intrinsic::getOrInsertDeclaration(
    ctx.Module.get(), llvm::Intrinsic::coro_suspend_retcon, {ctx.Builder.getInt1Ty()});
  ctx.Builder.CreateCall(
    suspend, {yield != nullptr ? yield : llvm::PoisonValue::get(yield_ty)}, "once.unwind");
}

auto spp::codegen::EmitOnceEpilogue(
  LlvmGenerator const &gen,
  LlvmCtx &ctx)
  -> void {
  // Every path through the body yields ("SppGenOnceFinishesWithoutYieldingError"),
  // and leaves through "ret"'s branch here.
  const auto fn = ctx.Builder.GetInsertBlock()->getParent();
  if (not ctx.Builder.GetInsertBlock()->hasTerminator()) { ctx.Builder.CreateBr(gen.FinalBlock); }
  gen.FinalBlock->insertInto(fn);
  ctx.Builder.SetInsertPoint(gen.FinalBlock);
  ctx.Builder.CreateIntrinsic(
    llvm::Intrinsic::coro_end, {},
    {gen.Handle, ctx.Builder.getFalse(), llvm::ConstantTokenNone::get(*ctx.Context)});
  ctx.Builder.CreateUnreachable();
}

auto spp::codegen::EmitOnceCall(
  llvm::FunctionType *const ramp_ty,
  llvm::Value *const callee,
  Vec<llvm::Value*> args,
  Vec<llvm::OperandBundleDef> const &bundles,
  LlvmCtx &ctx)
  -> llvm::Value* {
  // A ramp is called through "llvm.coro.prepare.retcon" until it is split:
  // the unsplit body never returns, which interprocedural passes would read
  // into the call.
  const auto ret_ty = llvm::cast<llvm::StructType>(ramp_ty->getReturnType());
  const auto record_ty = OnceRecordType(ret_ty->getElementType(1), ctx);
  const auto record = LlvmEntryAlloca(record_ty, "once.frame", ctx);
  const auto buffer = LlvmEntryAlloca(
    llvm::ArrayType::get(ctx.Builder.getInt64Ty(), kOnceBufferWords), "once.buffer", ctx);

  // The record and buffer are this call's, reused each time it runs: round a
  // loop the frame the last run made is still live ("a = view(i)", with "a"
  // outside), and the ramp would write over it. It is finished first; the
  // continuation is null until a run sets it, so the first finishes nothing.
  {
    auto entry = llvm::IRBuilder(record->getParent(), std::next(record->getIterator()));
    entry.CreateStore(
      llvm::ConstantPointerNull::get(ctx.Builder.getPtrTy()), entry.CreateStructGEP(record_ty, record, 0));
  }
  EmitOnceFinish(record, ctx);
  const auto prepared = llvm::isa<llvm::Function>(callee)
    ? ctx.Builder.CreateIntrinsic(llvm::Intrinsic::coro_prepare_retcon, {}, {callee}, {}, "once.ramp.fn")
    : callee;
  args.emplace_back(buffer);
  const auto ramp = ctx.Builder.CreateCall(ramp_ty, prepared, args, bundles, "once.ramp");
  ctx.Builder.CreateStore(
    ctx.Builder.CreateExtractValue(ramp, {0}, "once.cont"),
    ctx.Builder.CreateStructGEP(record_ty, record, 0, "once.cont.slot"));
  ctx.Builder.CreateStore(buffer, ctx.Builder.CreateStructGEP(record_ty, record, 1, "once.buffer.slot"));
  ctx.Builder.CreateStore(
    ctx.Builder.CreateExtractValue(ramp, {1}, "once.yield"),
    ctx.Builder.CreateStructGEP(record_ty, record, 2, "once.yield.slot"));
  return record;
}

auto spp::codegen::EmitOnceRead(
  llvm::Value *const record,
  llvm::Type *const yield_type,
  LlvmCtx &ctx)
  -> llvm::Value* {
  const auto record_ty = OnceRecordType(yield_type, ctx);
  return ctx.Builder.CreateLoad(
    yield_type, ctx.Builder.CreateStructGEP(record_ty, record, 2, "once.yield.slot"), "once.yield");
}

auto spp::codegen::EmitOnceFinish(
  llvm::Value *const record,
  LlvmCtx &ctx)
  -> void {
  // The continuation is null if the body finished in the ramp.
  const auto ptr_ty = ctx.Builder.getPtrTy();
  const auto head_ty = OnceRecordType(ptr_ty, ctx);
  const auto cont = ctx.Builder.CreateLoad(
    ptr_ty, ctx.Builder.CreateStructGEP(head_ty, record, 0, "once.cont.slot"), "once.cont");
  const auto buffer = ctx.Builder.CreateLoad(
    ptr_ty, ctx.Builder.CreateStructGEP(head_ty, record, 1, "once.buffer.slot"), "once.buffer");
  const auto func = ctx.Builder.GetInsertBlock()->getParent();
  const auto live_bb = llvm::BasicBlock::Create(*ctx.Context, "once.finish", func);
  const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, "once.finished", func);
  ctx.Builder.CreateCondBr(ctx.Builder.CreateIsNotNull(cont, "once.live"), live_bb, done_bb);

  ctx.Builder.SetInsertPoint(live_bb);
  const auto cont_ty = llvm::FunctionType::get(ctx.Builder.getVoidTy(), {ptr_ty, ctx.Builder.getInt1Ty()}, false);
  const auto call = ctx.Builder.CreateCall(cont_ty, cont, {buffer, ctx.Builder.getFalse()}, CfiOnceCallBundles(ctx));
  call->addParamAttr(1, llvm::Attribute::ZExt);
  // Finished once: a later finish of the same record ("EmitOnceCall") is none.
  ctx.Builder.CreateStore(
    llvm::ConstantPointerNull::get(ptr_ty), ctx.Builder.CreateStructGEP(head_ty, record, 0, "once.cont.slot"));
  ctx.Builder.CreateBr(done_bb);
  ctx.Builder.SetInsertPoint(done_bb);
}
