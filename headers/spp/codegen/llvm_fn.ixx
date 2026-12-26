module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_fn;
import spp.codegen.llvm_abi_signature;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct TypeAst);
use(spp::codegen, struct FnParamAttrs);
use(spp::codegen, struct LlvmFnWrapper);
use(spp::codegen, struct LlvmVarSymbolInfo);

/// What "ApplyFnAttrs" reads of a parameter: whether it is a borrow ("&mut" when "IsMut"), whether a "&" one may be
/// promised "readonly" (the caller's call: nothing writes through it), and what it points at (null when unsized).
SPP_EXP_CLS struct spp::codegen::FnParamAttrs {
  bool IsBorrow = false;
  bool IsMut = false;
  bool ReadOnly = false;
  llvm::Type *Pointee = nullptr;
};

/// This wrapper is used as a shared pointer, wrapping the internal LLVM
/// function, allowing it to be shared between cloned functions, and a
/// one-place update mechanism too.
SPP_EXP_CLS struct spp::codegen::LlvmFnWrapper {
  llvm::Function *Target;

  /// How its convention passes and returns its values ("EmitAbiCall").
  AbiSignature Signature;
};

namespace spp::codegen {
  /// To fix cross-module declaration errors, functions declared/defined in
  /// other modules need their declarations brought into the current LLVM
  /// module, so they're accessible in the individual TU. This function either
  /// adds the declaration into this module, or if it is already here no work
  /// needs to be done. Either way, the declaration is returned.
  SPP_EXP_FUN auto GetOrAddTargetIntoCurrentModule(
    llvm::Function const &target,
    llvm::Module &current_module) -> llvm::Function*;

  /// The llvm function of "proto" (a call's target, a "drop", a function used as a value), in the module being
  /// emitted. One nothing has declared yet (an instance only codegen reaches) is declared first, into the module that
  /// owns its definition, from its own scope. Ices if it cannot be.
  SPP_EXP_FUN auto FnOf(
    asts::FunctionPrototypeAst &proto, ScopeManager const &sm, LlvmCtx &ctx) -> llvm::Function*;

  /// The global constant equivalent of the above function; "cmp" statements can
  /// be defined in one module, and accessed in another, so again we need to
  /// expose the declaration into the current TU. Defined with external linkage,
  /// so the definition still remains in one place.
  SPP_EXP_FUN auto GetOrAddGlobalIntoCurrentModule(
    llvm::GlobalVariable const &target,
    llvm::Module &current_module) -> llvm::GlobalVariable*;

  /// Read the global constant a "cmp" symbol is held in, from the module being
  /// emitted into, as the type it is read as.
  SPP_EXP_FUN auto LoadGlobalConstant(
    LlvmVarSymbolInfo const &info, llvm::Twine const &name,
    LlvmCtx &ctx) -> llvm::Value*;

  /// Build the value that a function genuinely is, when used as one: the same
  /// "{ fn_ptr, env_ptr }" that a closure is for the unified functional type.
  /// The pointer is to a thunk rather than to "target", as a call through the
  /// pair passes the environment first, and a plain function doesn't have a
  /// parameter for it. It takes and returns the S++ values, whatever "target"'s
  /// own convention, as the call through the pair does. The thunk is emitted
  /// once per module and function type, and reused after that.
  SPP_EXP_FUN auto BuildFnValue(
    LlvmFnWrapper const &target, TypeRef const &fn_sup,
    LlvmCtx &ctx) -> llvm::Constant*;

  /// The runtime's "sppc_malloc" ("ptr(usize)") and "sppc_free" ("void(ptr)"), declared into the module being emitted:
  /// what a closure's heap environment and a coroutine's frame are allocated and freed with.
  SPP_EXP_FUN auto SppcMallocFn(LlvmCtx const &ctx) -> llvm::Function*;
  SPP_EXP_FUN auto SppcFreeFn(LlvmCtx const &ctx) -> llvm::Function*;

  /// "void(ptr)": the type of a drop helper (a closure's "drop_captures", a "dyn" vtable's drop slot).
  SPP_EXP_FUN auto DropFnType(LlvmCtx const &ctx) -> llvm::FunctionType*;

  /// A closure's environment type is a header of an "i8" saying whether the
  /// environment owns its storage (heap => 1) or not (stack => 0) and a pointer
  /// to the function dropping its captures ("void(ptr env)", null when none
  /// needs dropping), then one field per capture.
  SPP_EXP_FUN auto ClosureEnvType(
    Vec<llvm::Type*> const &capture_tys, StrView name,
    LlvmCtx const &ctx) -> llvm::StructType*;

  /// The attributes an S++ function's definition promises of its parameters ("params", from llvm parameter "first"
  /// on) and return: "noundef" on each, and on a borrow lowered to a pointer "nonnull", "dereferenceable" and "align"
  /// (from its pointee), "noalias" if "&mut" (the checker refuses a second way to its place) and "readonly" if
  /// "ReadOnly"; "noundef" on a value return.
  SPP_EXP_FUN auto ApplyFnAttrs(llvm::Function &fn, Vec<FnParamAttrs> const &params, unsigned first) -> void;

  /// A borrow parameter's attributes ("ApplyFnAttrs"), the same for a function's and a closure's: "&mut" when
  /// "is_mut", its pointee's layout, and "readonly" for a "&" nothing writes through. Not a "self" (the method may be
  /// what writes, an "Atom"'s "store"), and not a pointee holding an "Atom" by value, the one std type written through
  /// a "&" of itself (directly, or in a field, element or variant member; what a pointer in it points at is other
  /// memory).
  SPP_EXP_FUN auto BorrowParamAttrs(
    TypeRef const &pointee, bool is_mut, bool is_self, analyse::scopes::Scope const &scope,
    LlvmCtx const &ctx) -> FnParamAttrs;

  /// Return from the function being emitted: "ret void" from one returning nothing (a generic instantiated to return
  /// "Void" still writes "ret <expr>"), "ret value", or "unreachable" where one returning a value has none (a body that
  /// never ends there: an abstract method's, one that diverges).
  SPP_EXP_FUN auto EmitFnReturn(llvm::Value *value, LlvmCtx &ctx) -> void;

  /// Make a closure's environment of type "env_ty" - on the heap when it may
  /// outlive the frame making it, else on the stack - and record which in its
  /// header, with "drop_captures" (null when no captures needs dropping).
  SPP_EXP_FUN auto EmitNewClosureEnv(
    llvm::StructType *env_ty, bool on_heap, llvm::Function *drop_captures,
    llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value*;

  /// The field of a closure's environment holding capture "i".
  SPP_EXP_FUN auto ClosureEnvCaptureIndex(std::size_t i) -> unsigned;

  /// Free a closure's environment, if it has one, and it owns its storage: what
  /// consuming a "FunMov" does, as its body has consumed the captures.
  SPP_EXP_FUN auto EmitReleaseClosureEnv(
    llvm::Value *env, LlvmCtx &ctx) -> void;

  /// Drop a closure's captures through its header, then free its environment as
  /// "EmitReleaseClosureEnv" does: what dropping a closure that was never
  /// consumed does.
  SPP_EXP_FUN auto EmitDropClosureEnv(
    llvm::Value *env, LlvmCtx &ctx) -> void;

  /// Record that "fn" is the function of the closure whose own type is
  /// "closure", for "DirectClosureCalls". Nothing when "closure" is not a
  /// closure's type.
  SPP_EXP_FUN auto StampClosureFn(
    llvm::Function &fn, TypeRef const &closure) -> void;

  /// Record that "call" is through a value of type "callee", for
  /// "DirectClosureCalls". Nothing when "callee" is not a closure's type (a
  /// "FunXxx" value, which may hold any function of its signature).
  SPP_EXP_FUN auto StampClosureCall(
    llvm::CallBase &call, TypeRef const &callee) -> void;

  /// Turn each call through a closure-typed value into a direct call to that
  /// closure's function. A closure's type is its own, so a value of it holds
  /// that one function. Runs on the linked module, as a generic instance
  /// calling a closure is often emitted in another module than the closure.
  /// A call stays indirect if its closure has no function or more than one
  /// (one emitted twice), or a function of another type.
  SPP_EXP_FUN auto DirectClosureCalls(llvm::Module &llvm_mod) -> void;
}
