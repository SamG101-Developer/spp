#include <llvm/Analysis/CGSCCPassManager.h>
#include <llvm/Analysis/ValueTracking.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/PassManager.h>
#include <llvm/Transforms/Coroutines/CoroEarly.h>
#include <llvm/Transforms/Coroutines/CoroSplit.h>
#include <llvm/Transforms/IPO/FunctionAttrs.h>
#include <llvm/Transforms/Scalar/EarlyCSE.h>
#include <llvm/Transforms/Scalar/SROA.h>
#include <llvm/Transforms/Scalar/SimplifyCFG.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <spp/macros.hpp>
#include <spp/codegen/llvm_passes.hpp>
import spp.utils.types;
import genex;

namespace spp::codegen {
  namespace {
    /// Split the "GenOnce" ramps first; see "AddOnceSplitPass".
    struct SplitOnceEarlyPass : llvm::PassInfoMixin<SplitOnceEarlyPass> {
      bool InferAttrs;
      auto run(llvm::Module &llvm_mod, llvm::ModuleAnalysisManager &mam) const -> llvm::PreservedAnalyses;
    };
  }

  /// How many times a ramp has its split callees inlined, each round inlining
  /// what the last one exposed (a continuation, once its ramp is inlined).
  constexpr auto kInlineRounds = 4;

  /// Whether "fn" is a "retcon.once" ramp ("codegen::EmitOncePrologue").
  static auto IsOnceRamp(llvm::Function &fn) -> bool;

  /// What "CoroCleanup" does to a split ramp or continuation, done at once:
  /// the "llvm.coro.begin" over a "llvm.coro.id.retcon.once" is its frame. Left
  /// in, a ramp inlined into a coroutine not yet split gives that coroutine a
  /// second "llvm.coro.begin", which "CoroSplit" rejects.
  static auto StripOnceRemnants(llvm::Function &fn) -> void;

  /// The function "call" calls, looking through "llvm.coro.prepare.retcon",
  /// which "CoroSplit" replaces with the ramp it names, and through the pair
  /// an inlined ramp returns (its continuation, a constant).
  static auto CalledFn(llvm::CallBase &call) -> llvm::Function*;

  /// Inline into the unsplit ramp "fn" its calls to split ramps and their
  /// continuations ("split"), so that a frame it holds across its "gen" ("gen
  /// &xs[i]" holds the frames of "xs[i]") is kept to what it really holds and
  /// fits the caller's buffer. Returns whether anything was inlined.
  static auto InlineSplitCallees(llvm::Function &fn, Set<llvm::Function*> const &split) -> bool;
}

auto spp::codegen::IsOnceRamp(llvm::Function &fn) -> bool {
  return fn.isPresplitCoroutine() and genex::any_of(llvm::instructions(fn), [](auto const &inst) {
    auto const *const intrinsic = llvm::dyn_cast<llvm::IntrinsicInst>(&inst);
    return intrinsic != nullptr and intrinsic->getIntrinsicID() == llvm::Intrinsic::coro_id_retcon_once;
  });
}

auto spp::codegen::StripOnceRemnants(llvm::Function &fn) -> void {
  auto begins = Vec<llvm::IntrinsicInst*>();
  for (auto &inst : llvm::instructions(fn)) {
    auto *const begin = llvm::dyn_cast<llvm::IntrinsicInst>(&inst);
    if (begin == nullptr or begin->getIntrinsicID() != llvm::Intrinsic::coro_begin) { continue; }
    auto const *const id = llvm::dyn_cast<llvm::IntrinsicInst>(begin->getArgOperand(0));
    if (id != nullptr and id->getIntrinsicID() == llvm::Intrinsic::coro_id_retcon_once) { begins.emplace_back(begin); }
  }
  for (auto *const begin : begins) {
    auto *const id = llvm::cast<llvm::Instruction>(begin->getArgOperand(0));
    begin->replaceAllUsesWith(begin->getArgOperand(1));
    begin->eraseFromParent();
    if (id->use_empty()) { id->eraseFromParent(); }
  }
}

auto spp::codegen::CalledFn(
  llvm::CallBase &call) -> llvm::Function* {
  auto *callee = call.getCalledOperand();
  if (auto *const part = llvm::dyn_cast<llvm::ExtractValueInst>(callee); part != nullptr) {
    if (auto *const inserted = llvm::FindInsertedValue(part->getAggregateOperand(), part->getIndices())) {
      callee = inserted;
    }
  }
  auto *const prepare = llvm::dyn_cast<llvm::IntrinsicInst>(callee);
  if (prepare != nullptr and prepare->getIntrinsicID() == llvm::Intrinsic::coro_prepare_retcon) {
    callee = prepare->getArgOperand(0);
  }
  return llvm::dyn_cast<llvm::Function>(callee->stripPointerCasts());
}

auto spp::codegen::InlineSplitCallees(
  llvm::Function &fn, Set<llvm::Function*> const &split) -> bool {
  // "InlineFunction" does not read attributes: a "noinline" ramp is skipped
  // here ("!std::llvm::no_inline"), its frame in the caller's buffer.
  auto calls = Vec<llvm::CallBase*>();
  for (auto &inst : llvm::instructions(fn)) {
    auto *const call = llvm::dyn_cast<llvm::CallBase>(&inst);
    auto *const callee = call != nullptr ? CalledFn(*call) : nullptr;
    if (callee != nullptr and split.contains(callee) and not callee->hasFnAttribute(llvm::Attribute::NoInline)) {
      calls.emplace_back(call);
    }
  }
  for (auto *const call : calls) {
    auto *const prepare = llvm::dyn_cast<llvm::Instruction>(call->getCalledOperand());
    call->setCalledOperand(CalledFn(*call));
    if (prepare != nullptr and prepare->use_empty()) { prepare->eraseFromParent(); }
    auto info = llvm::InlineFunctionInfo();
    static_cast<void>(llvm::InlineFunction(*call, info));
  }
  return not calls.empty();
}

auto spp::codegen::SplitOnceEarlyPass::run(
  llvm::Module &llvm_mod, llvm::ModuleAnalysisManager &mam) const -> llvm::PreservedAnalyses {
  // The other coroutines ("Gen") are split with the inliner as usual, so they
  // are hidden from "CoroSplit" here and given back after.
  auto ramps = Vec<llvm::Function*>();
  auto parked = Vec<llvm::Function*>();
  for (auto &fn : llvm_mod) {
    if (not fn.isPresplitCoroutine()) { continue; }
    (IsOnceRamp(fn) ? ramps : parked).emplace_back(&fn);
  }
  if (ramps.empty()) { return llvm::PreservedAnalyses::all(); }

  // Every coroutine is still marked presplit here, which the inference skips.
  if (InferAttrs) {
    auto infer = ModulePassManager();
    infer.addPass(llvm::createModuleToPostOrderCGSCCPassAdaptor(llvm::PostOrderFunctionAttrsPass()));
    mam.invalidate(llvm_mod, infer.run(llvm_mod, mam));
  }

  // A ramp simplified first keeps out of its frame what lives only until the
  // "gen" (its parameters' slots), so the frame fits the caller's buffer.
  auto &fam = mam.getResult<llvm::FunctionAnalysisManagerModuleProxy>(llvm_mod).getManager();
  auto simplify = FunctionPassManager();
  simplify.addPass(llvm::SROAPass(llvm::SROAOptions::ModifyCFG));
  simplify.addPass(llvm::EarlyCSEPass());
  simplify.addPass(llvm::SROAPass(llvm::SROAOptions::ModifyCFG));
  simplify.addPass(llvm::SimplifyCFGPass());
  for (auto *const fn : ramps) { fam.invalidate(*fn, simplify.run(*fn, fam)); }

  // Split bottom-up, a ramp only once every ramp it calls is split and inlined
  // into it with its continuations ("InlineSplitCallees"); a ramp calling
  // itself, or one in a cycle, splits as it is once nothing else is left.
  // "CoroEarly" runs once: it marks every ramp presplit, ready or not. The
  // switch-ABI coroutines are parked only after it, as it asserts that one
  // is still marked presplit; they need hiding from "CoroSplit" alone.
  auto early = ModulePassManager();
  early.addPass(llvm::CoroEarlyPass());
  early.run(llvm_mod, mam);
  for (auto *const fn : parked) { fn->removeFnAttr(llvm::Attribute::PresplitCoroutine); }
  auto split_fns = Set<llvm::Function*>();
  auto pending = Set<llvm::Function*>(ramps.begin(), ramps.end());
  auto cleanup = FunctionPassManager();
  cleanup.addPass(llvm::SimplifyCFGPass());
  while (not pending.empty()) {
    auto ready = Vec<llvm::Function*>();
    for (auto *const fn : ramps) {
      if (not pending.contains(fn)) { continue; }
      const auto waits = genex::any_of(llvm::instructions(*fn), [&](auto &inst) {
        auto *const call = llvm::dyn_cast<llvm::CallBase>(&inst);
        auto *const callee = call != nullptr ? CalledFn(*call) : nullptr;
        return callee != fn and pending.contains(callee);
      });
      if (not waits) { ready.emplace_back(fn); }
    }
    if (ready.empty()) { ready.assign(pending.begin(), pending.end()); }

    // Inlined, a ramp's continuation is a constant to inline in turn, once
    // simplified to one. The rounds are bounded for a ramp calling itself.
    for (auto *const fn : ready) {
      for (auto round = 0; round < kInlineRounds and InlineSplitCallees(*fn, split_fns); ++round) {
        fam.invalidate(*fn, llvm::PreservedAnalyses::none());
        fam.invalidate(*fn, simplify.run(*fn, fam));
      }
    }

    for (auto *const fn : pending) {
      if (not genex::contains(ready, fn)) { fn->removeFnAttr(llvm::Attribute::PresplitCoroutine); }
    }
    auto before = Set<llvm::Function*>();
    for (auto &fn : llvm_mod) { before.emplace(&fn); }
    mam.invalidate(llvm_mod, llvm::PreservedAnalyses::none());
    auto split = ModulePassManager();
    split.addPass(llvm::createModuleToPostOrderCGSCCPassAdaptor(llvm::CoroSplitPass(true)));
    split.run(llvm_mod, mam);
    for (auto *const fn : ready) { pending.erase(fn); }
    for (auto *const fn : pending) { fn->addFnAttr(llvm::Attribute::PresplitCoroutine); }

    // A continuation keeps the blocks of the ramp's path to its "gen", unreached
    // and still holding the suspend, unless simplified (as at O0 nothing would).
    for (auto *const fn : ready) {
      StripOnceRemnants(*fn);
      split_fns.emplace(fn);
    }
    for (auto &fn : llvm_mod) {
      if (before.contains(&fn) or fn.isDeclaration()) { continue; }
      StripOnceRemnants(fn);
      fam.invalidate(fn, cleanup.run(fn, fam));
      split_fns.emplace(&fn);
    }
  }
  for (auto *const fn : parked) { fn->addFnAttr(llvm::Attribute::PresplitCoroutine); }

  // A ramp and its continuation are inlined into every other function that
  // calls them too ("Gen" bodies included), as the subroutines they replace
  // were: left as calls until
  // the inliner reaches the caller, the frame they are handed escapes, and
  // what the callee reads through the yield is not known unchanged (an
  // argument it is passed is not promoted).
  for (auto &fn : llvm_mod) {
    if (fn.isDeclaration() or split_fns.contains(&fn)) { continue; }
    for (auto round = 0; round < kInlineRounds and InlineSplitCallees(fn, split_fns); ++round) {
      fam.invalidate(fn, llvm::PreservedAnalyses::none());
      fam.invalidate(fn, simplify.run(fn, fam));
    }
  }
  return llvm::PreservedAnalyses::none();
}

auto spp::codegen::AddOnceSplitPass(
  ModulePassManager &mpm, const bool infer_attrs) -> void {
  mpm.addPass(SplitOnceEarlyPass{.InferAttrs = infer_attrs});
}
