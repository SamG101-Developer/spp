module;
#include <spp/macros.hpp>

module spp.codegen.llvm_abi_signature;
import spp.utils.types;
import llvm;
import std;

SPP_MOD_BEGIN
auto spp::codegen::AbiSignature::ReturnsThroughPointer() const -> bool {
  return Ret.How == AbiPass::Kind::Indirect;
}

auto spp::codegen::AbiSignature::ParamTypes() const -> Vec<llvm::Type*> {
  auto types = Vec<llvm::Type*>();
  if (ReturnsThroughPointer()) { types.emplace_back(Ret.Declared); }
  for (auto const &param : Params) { types.emplace_back(param.Declared); }
  return types;
}

auto spp::codegen::AbiSignature::ReturnType() const -> llvm::Type* {
  return ReturnsThroughPointer() ? llvm::Type::getVoidTy(Ret.Value->getContext()) : Ret.Declared;
}

SPP_MOD_END
