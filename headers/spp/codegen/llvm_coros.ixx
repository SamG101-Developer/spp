module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_coros;
import spp.utils.types;
import llvm;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct Ast);
use(spp::codegen, struct LlvmGenerator);
use(spp::codegen, struct LlvmCtx);

/// A coroutine's frame side, as its body is generated: the handle, the promise
/// ("State", of "StateType": a yield slot and a send slot) that "gen" and
/// "res" exchange values through, and the blocks every suspend branches to.
SPP_EXP_CLS struct spp::codegen::LlvmGenerator {
  llvm::Value *Handle;
  llvm::Value *State;
  llvm::StructType *StateType = nullptr;
  llvm::BasicBlock *CleanupBlock;
  llvm::BasicBlock *SuspendBlock;
  llvm::BasicBlock *FinalBlock;
  llvm::Value *Id = nullptr;
};

namespace spp::codegen {
  /// The coroutine "boot" at the top of "fn": the promise, "llvm.coro.id",
  /// the frame allocation and "llvm.coro.begin", and the detached cleanup,
  /// suspend and final blocks "EmitGenEpilogue" attaches.
  SPP_EXP_FUN auto EmitGenPrologue(
    llvm::Function &fn, llvm::Type *yield_type, llvm::Type *send_type,
    LlvmCtx &ctx) -> Shared<LlvmGenerator>;

  /// The initial suspend generators are lazy by: the body starts on the first
  /// resume. "destroy_edge" fills the block taken when the generator is
  /// destroyed before it was ever resumed.
  SPP_EXP_FUN auto EmitGenStart(
    LlvmGenerator const &gen, FuncRef<void()> destroy_edge,
    LlvmCtx &ctx) -> void;

  /// A "gen": store "yield" (none for a bare "gen") into the yield slot,
  /// suspend, and give back what the resumer sent. "destroy_edge" fills the
  /// block taken when the generator is destroyed parked here.
  SPP_EXP_FUN auto EmitGenYield(
    LlvmGenerator const &gen, llvm::Value *yield, FuncRef<void()> destroy_edge,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Running off the body: the final suspend, the frame's release and
  /// "llvm.coro.end", then the return of the handle, bare or packed into
  /// field "handle_field" of a class superimposing the generator.
  SPP_EXP_FUN auto EmitGenEpilogue(
    LlvmGenerator const &gen, Opt<unsigned> handle_field,
    LlvmCtx &ctx) -> void;

  /// A "res" on the generator "handle" (of type "gen_ref"): store what
  /// "send_value" makes (if given) into the send slot, resume, and give back
  /// the yielded value - tagged into "res_ref" ("Yield or GenDone"), with the
  /// finished case, unless the generator is a "GenOnce": its frame record
  /// ("EmitOnceCall") holds what it yielded, and "res_ref" is unread.
  SPP_EXP_FUN auto EmitGenResume(
    llvm::Value *handle, analyse::scopes::TypeRef const &gen_ref, analyse::scopes::TypeRef const &res_ref,
    Opt<FuncRef<llvm::Value*()>> send_value, asts::Ast const &at, analyse::scopes::ScopeManager &sm,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Destroy the frame behind "handle", a generator of type "gen_ref", unless
  /// it is null (never assigned one). A "GenOnce" is finished instead
  /// ("EmitOnceFinish").
  SPP_EXP_FUN auto EmitGenDestroy(
    llvm::Value *handle, analyse::scopes::TypeRef const &gen_ref, analyse::scopes::ScopeManager const &sm,
    LlvmCtx &ctx) -> void;

  /// What a "GenOnce" coroutine (a "retcon.once" ramp) returns: its
  /// continuation, null once the body has finished, then what it yielded.
  /// It takes its parameters, then the caller's buffer for its frame.
  SPP_EXP_FUN auto OnceRampType(
    llvm::Type *yield_type,
    LlvmCtx const &ctx) -> llvm::StructType*;

  /// The boot of the "GenOnce" ramp "fn": "llvm.coro.id.retcon.once" over the
  /// buffer it is passed last, and "llvm.coro.begin". The final block
  /// "EmitOnceEpilogue" attaches is where every exit of the body goes.
  SPP_EXP_FUN auto EmitOncePrologue(
    llvm::Function &fn,
    LlvmCtx &ctx) -> Shared<LlvmGenerator>;

  /// A "GenOnce"'s "gen": hand "yield" (none for a bare "gen") back to the
  /// caller, and carry on when the caller finishes the frame.
  SPP_EXP_FUN auto EmitOnceYield(
    LlvmGenerator const &gen, llvm::Value *yield,
    LlvmCtx &ctx) -> void;

  /// The final block of a "GenOnce" ramp: "llvm.coro.end".
  SPP_EXP_FUN auto EmitOnceEpilogue(
    LlvmGenerator const &gen,
    LlvmCtx &ctx) -> void;

  /// Call the "GenOnce" ramp "callee" (of type "ramp_ty") with "args" and a
  /// buffer: the frame record it fills ("{continuation, buffer, yield}"), on
  /// the stack of the function calling it, is the generator. The frame an
  /// earlier run of the same call left live (round a loop) is finished first.
  SPP_EXP_FUN auto EmitOnceCall(
    llvm::FunctionType *ramp_ty, llvm::Value *callee, Vec<llvm::Value*> args,
    Vec<llvm::OperandBundleDef> const &bundles, LlvmCtx &ctx) -> llvm::Value*;

  /// What the "GenOnce" whose frame record is "record" yielded, of
  /// "yield_type".
  SPP_EXP_FUN auto EmitOnceRead(
    llvm::Value *record, llvm::Type *yield_type,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Run the rest of the "GenOnce" body whose frame record is "record", after
  /// its "gen": what it still owns is dropped, and its frame freed. A record
  /// finished already, or never run, is left as it is.
  SPP_EXP_FUN auto EmitOnceFinish(
    llvm::Value *record,
    LlvmCtx &ctx) -> void;
}
