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
  /// finished case, unless the generator is a "GenOnce" ("res_ref" is then
  /// its yield type, and unread).
  SPP_EXP_FUN auto EmitGenResume(
    llvm::Value *handle, analyse::scopes::TypeRef const &gen_ref, analyse::scopes::TypeRef const &res_ref,
    Opt<FuncRef<llvm::Value*()>> send_value, asts::Ast const &at, analyse::scopes::ScopeManager &sm,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Destroy the frame behind "handle", a generator of type "gen_ref", unless
  /// it is null (never assigned one).
  SPP_EXP_FUN auto EmitGenDestroy(
    llvm::Value *handle, analyse::scopes::TypeRef const &gen_ref,
    LlvmCtx &ctx) -> void;
}
