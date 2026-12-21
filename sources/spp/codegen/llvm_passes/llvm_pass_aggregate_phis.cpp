#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/Analysis/ValueTracking.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/PassManager.h>

#include <spp/macros.hpp>
#include <spp/codegen/llvm_passes.hpp>
import spp.utils.types;
import genex;

namespace spp::codegen {
  namespace {
    /// Split aggregate phis; see "AddAggregatePhiPasses".
    struct SplitAggregatePhisPass : llvm::PassInfoMixin<SplitAggregatePhisPass> {
      static auto run(llvm::Function &fn, llvm::FunctionAnalysisManager &) -> llvm::PreservedAnalyses;
    };
  }

  /// The most fields one phi is split into. Each is a phi of its own, so a
  /// wide aggregate read in many places is left whole.
  static constexpr auto kMaxSplitFields = 8uz;

  /// Split "phi" into a phi per field its users read, if every user is an
  /// "extractvalue" of it and they read at most "kMaxSplitFields" fields.
  /// Each user is replaced by its field's phi and erased, then the phi.
  /// Whether it was split.
  static auto SplitPhi(llvm::PHINode &phi) -> bool;

  /// The value of field "indices" of "incoming", the value "phi" takes
  /// from "pred": the scalar inserted there or a constant's element if
  /// there is one, else an "extractvalue" at the end of "pred". "split_of"
  /// gives a field's own phi, which stands in for "phi" coming back to
  /// itself round a loop, whole or read through an "extractvalue".
  static auto FieldOnEdge(
    llvm::Value *incoming, llvm::BasicBlock &pred, llvm::ArrayRef<unsigned> indices,
    llvm::PHINode &phi, llvm::function_ref<llvm::PHINode*(llvm::ArrayRef<unsigned>)> split_of) -> llvm::Value*;
}

auto spp::codegen::SplitAggregatePhisPass::run(
  llvm::Function &fn, llvm::FunctionAnalysisManager &) -> llvm::PreservedAnalyses {
  // Splitting one phi can leave another (one of its incoming values)
  // read only by "extractvalue"s, so go round until nothing splits.
  auto changed = false;
  for (auto again = true; again;) {
    again = false;
    auto phis = Vec<llvm::PHINode*>();
    for (auto &bb : fn) {
      for (auto &phi : bb.phis()) {
        if (phi.getType()->isAggregateType()) { phis.emplace_back(&phi); }
      }
    }
    for (const auto phi : phis) {
      if (SplitPhi(*phi)) { again = changed = true; }
    }
  }
  if (not changed) { return llvm::PreservedAnalyses::all(); }
  auto preserved = llvm::PreservedAnalyses();
  preserved.preserveSet<llvm::CFGAnalyses>();
  return preserved;
}

auto spp::codegen::SplitPhi(
  llvm::PHINode &phi) -> bool {
  // Every user must read a field of the phi, and only a few distinct
  // fields may be read, or the phi stays whole.
  if (phi.use_empty()) { return false; }
  // The fields are copied: the "extractvalue"s holding them are erased.
  auto fields = Vec<Vec<unsigned>>();
  for (const auto user : phi.users()) {
    const auto extract = llvm::dyn_cast<llvm::ExtractValueInst>(user);
    if (extract == nullptr) { return false; }
    const auto indices = extract->getIndices();
    if (genex::none_of(fields, [&](auto const &field) { return llvm::ArrayRef(field) == indices; })) {
      fields.emplace_back(indices.begin(), indices.end());
    }
  }
  if (fields.size() > kMaxSplitFields) { return false; }

  // One phi per field, each taking that field of what the phi took on
  // every edge. All are made before any is filled, as an edge may read
  // another field of the phi round a loop. A predecessor may come in on
  // several edges (a switch), and a phi must take one value from it, so
  // each is worked out once.
  const auto loc = llvm::cast<llvm::Instruction>(*phi.user_begin())->getDebugLoc();
  auto splits = Vec<llvm::PHINode*>();
  for (auto const &field : fields) {
    const auto type = llvm::ExtractValueInst::getIndexedType(phi.getType(), field);
    splits.emplace_back(llvm::PHINode::Create(type, phi.getNumIncomingValues(), "phi.field", phi.getIterator()));
    splits.back()->setDebugLoc(loc);
  }
  const auto split_of = [&](const llvm::ArrayRef<unsigned> indices) -> llvm::PHINode* {
    const auto at = genex::find_if(fields, [&](auto const &field) { return llvm::ArrayRef(field) == indices; });
    return at == fields.end() ? nullptr : splits[static_cast<std::size_t>(at - fields.begin())];
  };
  for (auto f = 0uz; f < fields.size(); ++f) {
    auto on_edge = Map<llvm::BasicBlock*, llvm::Value*>();
    for (auto i = 0u; i < phi.getNumIncomingValues(); ++i) {
      const auto pred = phi.getIncomingBlock(i);
      auto [it, fresh] = on_edge.try_emplace(pred, nullptr);
      if (fresh) { it->second = FieldOnEdge(phi.getIncomingValue(i), *pred, fields[f], phi, split_of); }
      splits[f]->addIncoming(it->second, pred);
    }
  }

  // Each "extractvalue" becomes its field's phi. The users are copied
  // out first: erasing them changes the list being walked.
  const auto users = Vec<llvm::User*>(phi.user_begin(), phi.user_end());
  for (const auto user : users) {
    const auto extract = llvm::cast<llvm::ExtractValueInst>(user);
    extract->replaceAllUsesWith(split_of(extract->getIndices()));
    extract->eraseFromParent();
  }

  // "FieldOnEdge" never reads the phi itself (its splits stand in), so
  // nothing reads it now.
  phi.eraseFromParent();
  return true;
}

auto spp::codegen::FieldOnEdge(
  llvm::Value *incoming, llvm::BasicBlock &pred, const llvm::ArrayRef<unsigned> indices,
  llvm::PHINode &phi, const llvm::function_ref<llvm::PHINode*(llvm::ArrayRef<unsigned>)> split_of) -> llvm::Value* {
  if (incoming == &phi) { return split_of(indices); }
  if (const auto found = llvm::FindInsertedValue(incoming, indices)) {
    // A field of the phi read round a loop: "extractvalue" users of the
    // phi are erased, so its field's split takes its place.
    const auto extract = llvm::dyn_cast<llvm::ExtractValueInst>(found);
    if (extract == nullptr or extract->getAggregateOperand() != &phi) { return found; }
    return split_of(extract->getIndices());
  }
  const auto extract = llvm::ExtractValueInst::Create(
    incoming, indices, "phi.field.in", pred.getTerminator()->getIterator());
  extract->setDebugLoc(pred.getTerminator()->getDebugLoc());
  return extract;
}

auto spp::codegen::AddAggregatePhiPasses(
  llvm::FunctionPassManager &fpm) -> void {
  fpm.addPass(SplitAggregatePhisPass());
}
