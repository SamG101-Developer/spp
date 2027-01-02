#include "test_macros.hpp"

import spp.codegen.llvm_support;
import spp.codegen.llvm_target;
import spp.utils.files;
import llvm;

// What a target can be built with, as LLVM reports it, and that an error LLVM reports stops the object being kept.

TEST(TestTargetSupport, test_safe_stack_where_llvm_has_an_unsafe_stack_pointer) {
  for (const auto triple : {
    "x86_64-unknown-linux-gnu", "i686-unknown-linux-gnu", "aarch64-unknown-linux-gnu", "riscv64-unknown-linux-gnu",
    "s390x-unknown-linux-gnu", "sparc64-unknown-linux-gnu", "x86_64-apple-macos"}) {
    EXPECT_TRUE(spp::codegen::DoesTargetSupportSafeStack(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_no_safe_stack_where_llvm_has_no_unsafe_stack_pointer) {
  for (const auto triple : {
    "powerpc64le-unknown-linux-gnu", "powerpc64-unknown-linux-gnu", "powerpc-unknown-linux-gnu",
    "wasm32-unknown-wasip1", "x86_64-pc-windows-msvc", "aarch64-pc-windows-msvc", "x86_64-w64-windows-gnu"}) {
    EXPECT_FALSE(spp::codegen::DoesTargetSupportSafeStack(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_safe_stack_canary_where_llvm_has_stack_chk_fail) {
  for (const auto triple : {
    "x86_64-unknown-linux-gnu", "aarch64-unknown-linux-gnu", "x86_64-unknown-linux-musl", "x86_64-apple-macos",
    "aarch64-apple-macos", "x86_64-w64-windows-gnu"}) {
    EXPECT_TRUE(spp::codegen::DoesTargetSupportSafeStackCanary(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_no_safe_stack_canary_on_msvc) {
  for (const auto triple : {"x86_64-pc-windows-msvc", "aarch64-pc-windows-msvc", "i686-pc-windows-msvc"}) {
    EXPECT_FALSE(spp::codegen::DoesTargetSupportSafeStackCanary(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_gpu_and_16_bit_targets_are_unsupported) {
  for (const auto triple : {
    "nvptx64-nvidia-cuda", "amdgcn-amd-amdhsa", "spirv64-unknown-unknown", "dxil-pc-shadermodel6.3-library",
    "avr-unknown-unknown", "msp430-none-elf"}) {
    EXPECT_TRUE(spp::codegen::UnsupportedTargetReason(llvm::Triple(triple)).has_value()) << triple;
  }
}

TEST(TestTargetSupport, test_other_targets_can_be_tried) {
  for (const auto triple : {
    "x86_64-unknown-linux-gnu", "i686-unknown-linux-gnu", "aarch64-apple-macos", "x86_64-pc-windows-msvc",
    "m68k-unknown-linux-gnu", "wasm32-unknown-wasip1", "hexagon-unknown-linux-musl", "riscv32-unknown-linux-gnu"}) {
    EXPECT_FALSE(spp::codegen::UnsupportedTargetReason(llvm::Triple(triple)).has_value()) << triple;
  }
}

TEST(TestTargetSupport, test_selecting_an_unsupported_target_fails) {
  // Whichever backends are linked in, and leaving the target as it was.
  EXPECT_FALSE(spp::codegen::SelectTarget("avr"));
  EXPECT_FALSE(spp::codegen::SelectTarget("nvptx64-nvidia-cuda"));
  EXPECT_TRUE(spp::codegen::TargetIsHost());
}

TEST(TestTargetSupport, test_a_tested_target_by_any_vendor_or_version) {
  for (const auto triple : {
    "x86_64-unknown-linux-gnu", "x86_64-pc-linux-gnu", "arm64-apple-darwin25.1.0", "aarch64-apple-macosx15.0",
    "aarch64-pc-windows-msvc", "hexagon-unknown-linux-musl"}) {
    EXPECT_TRUE(spp::codegen::IsTargetTested(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_untested_targets) {
  for (const auto triple : {
    "riscv32-unknown-linux-gnu", "sparc-unknown-linux-gnu", "bpfel-unknown-none", "riscv64-unknown-linux-musl"}) {
    EXPECT_FALSE(spp::codegen::IsTargetTested(llvm::Triple(triple))) << triple;
  }
}

TEST(TestTargetSupport, test_no_object_after_an_llvm_error) {
  const auto path = std::filesystem::temp_directory_path()
    / ("spp_target_support_" + std::to_string(std::random_device()()) + ".o");
  auto context = llvm::LLVMContext();
  auto mod = llvm::Module("m", context);
  spp::codegen::ApplyTargetToModule(mod);
  context.emitError("an error the backend reported");

  EXPECT_FALSE(spp::codegen::EmitObjectFile(mod, spp::utils::files::NativeString(path).c_str(), 2));
  EXPECT_FALSE(std::filesystem::exists(path));
}

TEST(TestTargetSupport, test_object_without_an_llvm_error) {
  const auto path = std::filesystem::temp_directory_path()
    / ("spp_target_support_" + std::to_string(std::random_device()()) + ".o");
  auto context = llvm::LLVMContext();
  auto mod = llvm::Module("m", context);
  spp::codegen::ApplyTargetToModule(mod);

  EXPECT_TRUE(spp::codegen::EmitObjectFile(mod, spp::utils::files::NativeString(path).c_str(), 2));
  EXPECT_TRUE(std::filesystem::exists(path));
  std::filesystem::remove(path);
}
