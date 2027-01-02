module;
#include <spp/macros.hpp>

module spp.codegen.llvm_layout;
import spp.analyse.scopes.symbols;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeRef);

auto spp::codegen::EmitPartPtr(
  TypeRef const &owner, llvm::Value *ptr, const std::size_t index, const bool is_array, llvm::Twine const &label,
  LlvmCtx &ctx) -> llvm::Value* {
  auto const &layout = LayoutOf(owner, ctx);
  if (is_array) {
    const auto i32_ty = llvm::Type::getInt32Ty(*ctx.Context);
    const auto element = llvm::ConstantInt::get(i32_ty, static_cast<std::uint32_t>(index));
    return ctx.Builder.CreateInBoundsGEP(layout.LlvmType, ptr, {llvm::ConstantInt::get(i32_ty, 0), element}, label);
  }
  return ctx.Builder.CreateStructGEP(layout.LlvmType, ptr, layout.FieldIndex(index), label);
}
