module spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;

/// [CHECKED]
auto spp::codegen::LlvmEntryAlloca(
  llvm::Type *const type, llvm::Twine const &name,
  LlvmCtx const *ctx) -> llvm::AllocaInst* {
  // Insert at the very top of the entry block, ahead of any "alloca"s already
  // placed there.
  const auto func = ctx->Builder.GetInsertBlock()->getParent();
  const auto entry = &func->getEntryBlock();
  auto entry_builder = llvm::IRBuilder(entry, entry->begin());
  return entry_builder.CreateAlloca(type, nullptr, name);
}

auto spp::codegen::LlvmEntrySpill(
  llvm::Value *const value, llvm::Twine const &name, LlvmCtx *const ctx) -> llvm::AllocaInst* {
  const auto slot = LlvmEntryAlloca(value->getType(), name, ctx);
  ctx->Builder.CreateStore(value, slot);
  return slot;
}
