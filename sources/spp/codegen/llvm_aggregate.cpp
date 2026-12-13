module;
#include <spp/macros.hpp>

module spp.codegen.llvm_aggregate;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.utils.ice;
import genex;

auto spp::codegen::PackedConstant(
  llvm::Type *type, Vec<Pair<std::uint64_t, llvm::Constant*>> const &parts, LlvmCtx *ctx) -> llvm::Constant* {
  auto const &dl = ctx->Module->getDataLayout();
  auto fields = Vec<llvm::Constant*>();
  auto at = std::uint64_t{0};
  const auto pad = [&](const std::uint64_t to) {
    if (to <= at) { return; }
    fields.emplace_back(llvm::Constant::getNullValue(llvm::ArrayType::get(ctx->Builder.getInt8Ty(), to - at)));
  };
  for (auto const &[offset, part] : parts) {
    pad(offset);
    fields.emplace_back(part);
    at = offset + dl.getTypeAllocSize(part->getType()).getFixedValue();
  }
  pad(dl.getTypeAllocSize(type).getFixedValue());
  return llvm::ConstantStruct::getAnon(*ctx->Context, fields, true);
}

auto spp::codegen::FieldOffset(llvm::Type *type, const unsigned index, LlvmCtx *ctx) -> std::uint64_t {
  const auto i32 = ctx->Builder.getInt32Ty();
  llvm::Value *const indices[] = {llvm::ConstantInt::get(i32, 0), llvm::ConstantInt::get(i32, index)};
  return static_cast<std::uint64_t>(ctx->Module->getDataLayout().getIndexedOffsetInType(type, indices));
}

auto spp::codegen::BuildAggregate(
  llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> const &elems, llvm::Twine const &name, LlvmCtx *ctx)
  -> llvm::Value* {
  const auto slot_type = [type](const unsigned index) {
    return type->isArrayTy() ? type->getArrayElementType() : type->getStructElementType(index);
  };
  const auto reshaped = genex::any_of(
    elems, [&](auto const &e) { return e.second->getType() != slot_type(e.first); });
  // Every element a constant of its slot's type: one constant, a slot not given poison. Folding an "insertvalue" chain
  // instead makes a whole new constant per element, kept, which is quadratic (8000 elements: 2 GB).
  const auto all_constant = genex::all_of(elems, [](auto const &e) { return llvm::isa<llvm::Constant>(e.second); });
  if (not reshaped and all_constant) {
    const auto count = type->isArrayTy() ? type->getArrayNumElements() : type->getStructNumElements();
    auto slots = Vec<llvm::Constant*>(count, nullptr);
    for (auto i = 0u; i < count; ++i) { slots[i] = llvm::PoisonValue::get(slot_type(i)); }
    for (auto const &[index, elem] : elems) { slots[index] = llvm::cast<llvm::Constant>(elem); }
    if (type->isArrayTy()) { return llvm::ConstantArray::get(llvm::cast<llvm::ArrayType>(type), slots); }
    return llvm::ConstantStruct::get(llvm::cast<llvm::StructType>(type), slots);
  }
  if (not reshaped) {
    auto out = static_cast<llvm::Value*>(llvm::PoisonValue::get(type));
    for (auto const &[index, elem] : elems) { out = ctx->Builder.CreateInsertValue(out, elem, {index}, name); }
    return out;
  }
  auto const &dl = ctx->Module->getDataLayout();
  auto parts = Vec<Pair<std::uint64_t, llvm::Constant*>>();
  for (auto const &[index, elem] : elems) {
    const auto elem_const = llvm::dyn_cast<llvm::Constant>(elem);
    if (elem_const == nullptr) { Ice("an element of another shape than its slot's outside a constant"); }
    const auto offset = type->isArrayTy()
      ? index * dl.getTypeAllocSize(type->getArrayElementType()).getFixedValue()
      : FieldOffset(type, index, ctx);
    parts.emplace_back(offset, elem_const);
  }
  genex::actions::sort(parts, {}, [](auto const &p) { return p.first; });
  return PackedConstant(type, parts, ctx);
}

auto spp::codegen::BuildAggregateInMemory(
  llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> elems, llvm::Twine const &name, LlvmCtx *ctx) -> llvm::Value* {
  const auto count = type->isArrayTy() ? type->getArrayNumElements() : type->getStructNumElements();
  const auto slot_type = [type](const unsigned index) {
    return type->isArrayTy() ? type->getArrayElementType() : type->getStructElementType(index);
  };

  // A constant context's aggregate is one constant, every slot given a value (a synthesized fat-pointer field, say).
  if (ctx->InConstantContext) {
    auto filled = Vec<bool>(count, false);
    for (auto const &[index, elem] : elems) {
      SPP_ASSERT(llvm::isa<llvm::Constant>(elem));
      filled[index] = true;
    }
    for (auto i = 0u; i < count; ++i) {
      if (not filled[i]) { elems.emplace_back(i, llvm::Constant::getNullValue(slot_type(i))); }
    }
    return BuildAggregate(type, elems, name, ctx);
  }

  // Every slot a constant of its own type: one constant, with no stack slot, per-element GEP and store, or load.
  const auto all_constant = elems.size() == count and genex::all_of(elems, [&](auto const &e) {
    return llvm::isa<llvm::Constant>(e.second) and e.second->getType() == slot_type(e.first);
  });
  if (all_constant) { return BuildAggregate(type, elems, name, ctx); }

  const auto slot = LlvmEntryAlloca(type, name + ".slot", ctx);
  for (auto const &[index, elem] : elems) {
    const auto elem_ptr = type->isArrayTy()
      ? ctx->Builder.CreateConstInBoundsGEP2_64(type, slot, 0, index, name + ".elem")
      : ctx->Builder.CreateStructGEP(type, slot, index, name + ".elem");
    ctx->Builder.CreateStore(elem, elem_ptr);
  }
  return ctx->Builder.CreateLoad(type, slot, name);
}
