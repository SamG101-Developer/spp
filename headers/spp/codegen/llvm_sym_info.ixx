module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_sym_info;
import spp.utils.types;
import llvm;
import std;

namespace spp::codegen {
  SPP_EXP_CLS struct LlvmTypeSymbolInfo {
    /// The LLVM type for this symbol. Null, or a struct with no body, until it
    /// is laid out, so read through "GetLlvmTypeOf" or "LayoutOf".
    llvm::Type *LlvmType = nullptr;

    /// Where each field is, for a layout that re-orders them to minimise
    /// padding. Empty for one that keeps the declared order (the C and packed
    /// layouts).
    Map<std::size_t, std::size_t> FieldIndexMap;

    /// The field of the llvm struct that declared field "decl_index" is.
    SPP_ATTR_NODISCARD auto FieldIndex(const std::size_t decl_index) const -> std::uint32_t {
      const auto it = FieldIndexMap.find(decl_index);
      return static_cast<std::uint32_t>(it != FieldIndexMap.end() ? it->second : decl_index);
    }
  };

  SPP_EXP_CLS struct LlvmVarSymbolInfo {
    /// The llvm allocation for the local variable a variable symbol represents.
    llvm::Value *Alloca = nullptr;

    /// The type a global constant is read as, when its initialiser is laid out
    /// as that type in another shape (a variant member built as a packed
    /// struct); null to read the global's own.
    llvm::Type *ValueType = nullptr;

    /// The variable a debugger is told of, for a binding that can be moved (its
    /// type is not "Copy"): described by "#dbg_value"s of "Alloca", which a
    /// move ends and an assignment resumes. Null for any other binding.
    llvm::DILocalVariable *DiVariable = nullptr;
  };
}
