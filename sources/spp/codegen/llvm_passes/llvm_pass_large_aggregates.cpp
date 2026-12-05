#include <llvm/Analysis/ValueTracking.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Module.h>

#include <spp/macros.hpp>
#include <spp/codegen/llvm_passes.hpp>
import spp.utils.types;

namespace spp::codegen {
  /// The attribute marking an "!ffi" function ("codegen::kFfiFnAttr", not
  /// importable into a plain TU): its signature is the C ABI's ("llvm_abi"),
  /// never rewritten here.
  static constexpr auto kFfiAttr = "spp-ffi";

  /// Whether "type" is an aggregate kept in memory rather than handled as a
  /// value: 1 KB or more. LLVM crashes at 65536 scalars (64 KB at least); far
  /// below that a whole-value copy is already worse than a "memcpy". A small
  /// aggregate is left as a value, which the optimiser keeps in registers.
  static auto IsLarge(
    llvm::Type *type, llvm::DataLayout const &dl) -> bool;

  /// Whether "type" passes or returns a large aggregate. Call the "IsLarge" on
  /// the return type and every arg type of the LLVM call instruction.
  static auto HasLargeSignature(
    llvm::FunctionType const *type, llvm::DataLayout const &dl) -> bool;

  /// "type" with each large parameter passed by pointer ("byval"), and a large
  /// result written through a pointer added as the last parameter.
  static auto LoweredType(llvm::FunctionType *type, llvm::DataLayout const &dl) -> llvm::FunctionType*;

  /// "attrs" for the lowered signature of "type": a large parameter "byval" its
  /// type (its value attributes dropped), a large result's attributes dropped
  /// and its pointer "noalias".
  static auto LoweredAttrs(
    llvm::AttributeList const &attrs, llvm::FunctionType *type, llvm::DataLayout const &dl,
    llvm::LLVMContext &llvm_ctx) -> llvm::AttributeList;

  /// A stack slot for "type" at the start of "fn", so a loop does not grow the
  /// stack. Todo: "LlvmEntryAlloca" (llvm_alloca) without the "LlvmCtx": a
  /// plain TU cannot import it, nor call one declared over forward-declared
  /// types ("llvm-passes-plain-tu"). On the LLVM 24 bump (upstream-watch U25),
  /// make it a "LlvmEntryAlloca(llvm::Function&, ..)" overload there, which the
  /// "ctx" form calls; this and the AIR pass's "DeferChecks" flags use it.
  static auto EntryAlloca(llvm::Function &fn, llvm::Type *type, llvm::StringRef name) -> llvm::AllocaInst*;

  /// Rewrite "call" to the lowered signature: each large argument stored to a
  /// slot passed in its place, a large result written to a slot and read back
  /// where the result was used.
  static auto LowerCall(llvm::CallInst &call, llvm::DataLayout const &dl) -> void;

  /// "fn" rebuilt with the lowered signature, its body moved over: a large
  /// parameter read from its pointer, a large result stored through the last
  /// parameter before each return.
  static auto LowerFunction(llvm::Function &fn, llvm::DataLayout const &dl) -> llvm::Function*;

  /// A large value chosen where paths meet (a "case" or "if" giving one of
  /// several arrays) kept in a slot instead: each path stores its value there
  /// before it leaves for the join, which reads the slot back. The stores are
  /// lowered with the rest ("LowerStore"); a value from another such join is
  /// read from that join's slot by then.
  static auto LowerPhi(llvm::PHINode &phi) -> void;

  /// A store of a whole large value as a copy in memory: from where it was
  /// loaded ("memcpy"), or, for a constant, a fill ("memset", zeros or one
  /// repeated byte) or a copy of it from a private global. Anything else is
  /// left (and counted).
  static auto LowerStore(llvm::StoreInst &store, llvm::Module &llvm_mod) -> bool;
}

auto spp::codegen::IsLarge(
  llvm::Type *type, llvm::DataLayout const &dl) -> bool {
  return type->isAggregateType() and dl.getTypeAllocSize(type).getFixedValue() >= 1024;
}

auto spp::codegen::IsLargeAggregate(
  void *llvm_type, void *llvm_module) -> bool {
  return IsLarge(static_cast<llvm::Type*>(llvm_type), static_cast<llvm::Module*>(llvm_module)->getDataLayout());
}

auto spp::codegen::HasLargeSignature(
  llvm::FunctionType const *type, llvm::DataLayout const &dl) -> bool {
  if (IsLarge(type->getReturnType(), dl)) { return true; }
  for (const auto param : type->params()) {
    if (IsLarge(param, dl)) { return true; }
  }
  return false;
}

auto spp::codegen::LoweredType(
  llvm::FunctionType *type, llvm::DataLayout const &dl) -> llvm::FunctionType* {
  auto &llvm_ctx = type->getContext();
  const auto ptr = llvm::PointerType::get(llvm_ctx, 0);
  const auto out = IsLarge(type->getReturnType(), dl);
  auto params = Vec<llvm::Type*>();
  for (const auto param : type->params()) { params.emplace_back(IsLarge(param, dl) ? ptr : param); }
  if (out) { params.emplace_back(ptr); }
  return llvm::FunctionType::get(
    out ? llvm::Type::getVoidTy(llvm_ctx) : type->getReturnType(), params, type->isVarArg());
}

auto spp::codegen::LoweredAttrs(
  llvm::AttributeList const &attrs, llvm::FunctionType *type, llvm::DataLayout const &dl,
  llvm::LLVMContext &llvm_ctx) -> llvm::AttributeList {
  auto lowered = attrs;
  for (auto i = 0u; i < type->getNumParams(); ++i) {
    if (not IsLarge(type->getParamType(i), dl)) { continue; }
    lowered = lowered.removeParamAttributes(llvm_ctx, i);
    lowered = lowered.addParamAttribute(llvm_ctx, i, llvm::Attribute::getWithByValType(llvm_ctx, type->getParamType(i)));
  }
  if (IsLarge(type->getReturnType(), dl)) {
    lowered = lowered.removeAttributesAtIndex(llvm_ctx, llvm::AttributeList::ReturnIndex);
    lowered = lowered.addParamAttribute(llvm_ctx, type->getNumParams(), llvm::Attribute::NoAlias);
  }
  return lowered;
}

auto spp::codegen::EntryAlloca(
  llvm::Function &fn, llvm::Type *type, const llvm::StringRef name) -> llvm::AllocaInst* {
  auto builder = llvm::IRBuilder<>(&fn.getEntryBlock(), fn.getEntryBlock().getFirstInsertionPt());
  return builder.CreateAlloca(type, nullptr, name);
}

auto spp::codegen::LowerCall(
  llvm::CallInst &call, llvm::DataLayout const &dl) -> void {
  const auto old_type = call.getFunctionType();
  auto &fn = *call.getFunction();
  auto builder = llvm::IRBuilder<>(&call);

  auto args = Vec<llvm::Value*>();
  for (auto i = 0u; i < call.arg_size(); ++i) {
    const auto arg = call.getArgOperand(i);
    if (i >= old_type->getNumParams() or not IsLarge(arg->getType(), dl)) {
      args.emplace_back(arg);
      continue;
    }
    const auto slot = EntryAlloca(fn, arg->getType(), "large.arg");
    builder.CreateStore(arg, slot);
    args.emplace_back(slot);
  }
  const auto out = IsLarge(old_type->getReturnType(), dl) ? EntryAlloca(fn, old_type->getReturnType(), "large.ret") : nullptr;
  if (out != nullptr) { args.emplace_back(out); }

  auto bundles = llvm::SmallVector<llvm::OperandBundleDef>();
  call.getOperandBundlesAsDefs(bundles);
  const auto lowered = builder.CreateCall(LoweredType(old_type, dl), call.getCalledOperand(), args, bundles);
  lowered->setCallingConv(call.getCallingConv());
  lowered->setAttributes(LoweredAttrs(call.getAttributes(), old_type, dl, call.getContext()));
  lowered->setDebugLoc(call.getDebugLoc());
  if (out != nullptr) { call.replaceAllUsesWith(builder.CreateLoad(old_type->getReturnType(), out, "large.result")); }
  else if (not call.getType()->isVoidTy()) {
    lowered->takeName(&call);
    call.replaceAllUsesWith(lowered);
  }
  call.eraseFromParent();
}

auto spp::codegen::LowerFunction(
  llvm::Function &fn, llvm::DataLayout const &dl) -> llvm::Function* {
  const auto old_type = fn.getFunctionType();
  const auto lowered = llvm::Function::Create(
    LoweredType(old_type, dl), fn.getLinkage(), fn.getAddressSpace(), "", fn.getParent());
  lowered->copyAttributesFrom(&fn);
  lowered->setAttributes(LoweredAttrs(fn.getAttributes(), old_type, dl, fn.getContext()));
  lowered->copyMetadata(&fn, 0);
  lowered->takeName(&fn);
  if (fn.isDeclaration()) { return lowered; }

  lowered->splice(lowered->begin(), &fn);
  auto entry = llvm::IRBuilder<>(&lowered->getEntryBlock(), lowered->getEntryBlock().getFirstInsertionPt());
  for (auto i = 0u; i < old_type->getNumParams(); ++i) {
    auto &old_arg = *fn.getArg(i);
    auto &new_arg = *lowered->getArg(i);
    new_arg.takeName(&old_arg);
    const auto large = IsLarge(old_arg.getType(), dl);
    old_arg.replaceAllUsesWith(
      large ? static_cast<llvm::Value*>(entry.CreateLoad(old_arg.getType(), &new_arg, "large.param")) : &new_arg);
  }

  if (not IsLarge(old_type->getReturnType(), dl)) { return lowered; }
  auto returns = Vec<llvm::ReturnInst*>();
  for (auto &bb : *lowered) {
    if (const auto ret = llvm::dyn_cast<llvm::ReturnInst>(bb.getTerminator()); ret != nullptr) { returns.emplace_back(ret); }
  }
  for (const auto ret : returns) {
    auto builder = llvm::IRBuilder<>(ret);
    builder.CreateStore(ret->getReturnValue(), lowered->getArg(old_type->getNumParams()));
    builder.CreateRetVoid()->setDebugLoc(ret->getDebugLoc());
    ret->eraseFromParent();
  }
  return lowered;
}

auto spp::codegen::LowerPhi(
  llvm::PHINode &phi) -> void {
  // Allocate a slot for the phi type at the top of the function, called
  // "large.join". Handle store logic.
  const auto slot = EntryAlloca(*phi.getFunction(), phi.getType(), "large.join");
  for (auto i = 0u; i < phi.getNumIncomingValues(); ++i) {
    llvm::IRBuilder<>(phi.getIncomingBlock(i)->getTerminator()).CreateStore(phi.getIncomingValue(i), slot);
  }
  auto builder = llvm::IRBuilder<>(phi.getParent(), phi.getParent()->getFirstInsertionPt());
  const auto joined = builder.CreateLoad(phi.getType(), slot, "large.joined");
  joined->setDebugLoc(phi.getDebugLoc());
  phi.replaceAllUsesWith(joined);
  phi.eraseFromParent();
}

auto spp::codegen::LowerStore(
  llvm::StoreInst &store, llvm::Module &llvm_mod) -> bool {
  auto const &dl = llvm_mod.getDataLayout();
  const auto value = store.getValueOperand();
  const auto dst = store.getPointerOperand();
  const auto size = dl.getTypeAllocSize(value->getType()).getFixedValue();
  const auto align = store.getAlign();
  auto builder = llvm::IRBuilder<>(&store);

  const auto load = llvm::dyn_cast<llvm::LoadInst>(value);
  const auto constant = llvm::dyn_cast<llvm::Constant>(value);
  if (load != nullptr) { builder.CreateMemCpy(dst, align, load->getPointerOperand(), load->getAlign(), size); }
  else if (constant == nullptr) { return false; }
  else if (const auto byte = llvm::isBytewiseValue(constant, dl); byte != nullptr and not llvm::isa<llvm::UndefValue>(byte)) {
    builder.CreateMemSet(dst, byte, size, align);
  }
  else {
    const auto global = new llvm::GlobalVariable(
      llvm_mod, value->getType(), true, llvm::GlobalValue::PrivateLinkage, constant, "large.const");
    global->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
    global->setAlignment(align);
    builder.CreateMemCpy(dst, align, global, align, size);
  }
  store.eraseFromParent();
  if (load != nullptr and load->use_empty()) { load->eraseFromParent(); }
  return true;
}

auto spp::codegen::LowerLargeAggregates(
  void *llvm_module, bool *changed) -> unsigned long {
  auto &llvm_mod = *static_cast<llvm::Module*>(llvm_module);
  auto const &dl = llvm_mod.getDataLayout();

  // Deliberately filter away ffi functions (C ABI), intrinsic (doesn't use
  // large arrays) and variadic functions (aren't any). Coroutines are split
  // later. Todo: Check this filter is correct.
  const auto keeps_signature = [](llvm::Function const &fn) {
    return fn.isIntrinsic() or fn.hasFnAttribute(kFfiAttr) or fn.isVarArg() or fn.isPresplitCoroutine();
  };

  // Lists to store the calls that involve large arrays, and the phi nodes whose
  // type is a large array.
  auto calls = Vec<llvm::CallInst*>();
  auto phis = Vec<llvm::PHINode*>();

  // Iterate each function in the module, and for each function, iterate each
  // instruction. This effectively gets every executing instruction.
  for (auto &fn : llvm_mod) {
    for (auto &inst : llvm::instructions(fn)) {
      // Capture "is large" phi nodes, ie phi nodes that are arrays > 65K
      // elements. Store them in the phi list.
      if (const auto phi = llvm::dyn_cast<llvm::PHINode>(&inst); phi != nullptr and IsLarge(phi->getType(), dl)) {
        phis.emplace_back(phi);
      }

      // Check if the instruction is a function call instruction. If not, or it
      // is but doesn't use large arrays, then continue the loop.
      const auto call = llvm::dyn_cast<llvm::CallInst>(&inst);
      if (call == nullptr or not HasLargeSignature(call->getFunctionType(), dl)) { continue; }

      // If the callee is valid (no reason it shouldn't be), and we are not
      // deliberately filtering it away, store it in the calls list.
      if (const auto callee = call->getCalledFunction(); callee == nullptr or not keeps_signature(*callee)) {
        calls.emplace_back(call);
      }
    }
  }

  // Call the lowering modifiers for the phis and the calls that all involve
  // large arrays.
  for (const auto phi : phis) { LowerPhi(*phi); }
  for (const auto call : calls) { LowerCall(*call, dl); }

  // Then the functions themselves (defined here or only declared, so each
  // module rewrites the same ones), then every whole large value now stored:
  // the copies the rewrites above made, "let", fields, constants.
  auto fns = Vec<llvm::Function*>();
  for (auto &fn : llvm_mod) {
    if (HasLargeSignature(fn.getFunctionType(), dl) and not keeps_signature(fn)) { fns.emplace_back(&fn); }
  }
  for (const auto fn : fns) {
    const auto lowered = LowerFunction(*fn, dl);
    fn->replaceAllUsesWith(lowered);
    fn->eraseFromParent();
  }
  auto stores = Vec<llvm::StoreInst*>();
  for (auto &fn : llvm_mod) {
    for (auto &inst : llvm::instructions(fn)) {
      const auto store = llvm::dyn_cast<llvm::StoreInst>(&inst);
      if (store != nullptr and IsLarge(store->getValueOperand()->getType(), dl)) { stores.emplace_back(store); }
    }
  }
  *changed = not (phis.empty() and calls.empty() and fns.empty() and stores.empty());
  auto left = 0ul;
  for (const auto store : stores) { left += LowerStore(*store, llvm_mod) ? 0 : 1; }
  return left;
}
