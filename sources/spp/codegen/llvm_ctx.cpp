module;
#include <spp/macros.hpp>

module spp.codegen.llvm_ctx;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_target;
import spp.utils.ice;
import genex;

namespace spp::codegen {
  /// Stop with an internal error if "inst" handles an llvm "void" value: an
  /// operand of that type, a slot, load, merge or element of it, or a "ret" of
  /// a value of another type than its function's (a "{}" where it returns
  /// "void"). Run on every instruction "LlvmCtx::Builder" inserts.
  static auto CheckNoVoidValue(llvm::Instruction *inst) -> void;
}

SPP_MOD_BEGIN
spp::codegen::LlvmCtx::LlvmCtx(
  llvm::LLVMContext &context) :
  Context(&context),
  Module(nullptr),
  Builder(*Context, llvm::ConstantFolder(), llvm::IRBuilderCallbackInserter(CheckNoVoidValue)),
  Pending(MakeUnique<PendingTemporaries>()) {
}

spp::codegen::LlvmCtx::~LlvmCtx() = default;

auto spp::codegen::LlvmCtx::NewCtx(Str const &module_name, llvm::LLVMContext &context) -> Unique<LlvmCtx> {
  auto ctx = MakeUnique<LlvmCtx>(context);
  ctx->Module = MakeUnique<llvm::Module>(module_name, *ctx->Context);
  ctx->Module->setModuleIdentifier(module_name);
  ctx->Module->setSourceFileName(module_name);
  ApplyTargetToModule(*ctx->Module);
  return ctx;
}

SPP_MOD_END

auto spp::codegen::CheckNoVoidValue(llvm::Instruction *inst) -> void {
  const auto handles_void = [inst] {
    if (genex::any_of(inst->operands(), [](auto const &op) { return op->getType()->isVoidTy(); })) { return true; }
    switch (inst->getOpcode()) {
      case llvm::Instruction::Alloca:
        return llvm::cast<llvm::AllocaInst>(inst)->getAllocatedType()->isVoidTy();
      case llvm::Instruction::GetElementPtr:
        return llvm::cast<llvm::GetElementPtrInst>(inst)->getSourceElementType()->isVoidTy();
      case llvm::Instruction::Load:
      case llvm::Instruction::PHI:
      case llvm::Instruction::Select:
        return inst->getType()->isVoidTy();
      case llvm::Instruction::Ret:
        return inst->getNumOperands() != 0 and inst->getFunction() != nullptr
          and inst->getOperand(0)->getType() != inst->getFunction()->getReturnType();
      default:
        return false;
    }
  }();
  if (handles_void) {
    Ice(std::format(
      "A \"{}\" handles an llvm \"void\" value: \"Void\" lowers to \"{{}}\", and only a function's return is "
      "\"void\"", inst->getOpcodeName()));
  }
}
