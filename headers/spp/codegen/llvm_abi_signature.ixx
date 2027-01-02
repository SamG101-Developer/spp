module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_abi_signature;
import spp.utils.types;
import llvm;
import std;

use(spp::codegen, struct AbiPass);
use(spp::codegen, struct AbiSignature);
use(spp::codegen, struct AbiValue);

/// One value of a signature as S++ has it: its LLVM value type, whether it is a
/// signed integer, and whether its class stands for its one field
/// ("!ffi(transparent=true)") rather than for a struct.
SPP_EXP_CLS struct spp::codegen::AbiValue {
  llvm::Type *Type = nullptr;
  bool IsSigned = false;
  bool IsTransparent = false;
};

/// How one value crosses a call.
/// - Direct: as its LLVM value is. Every S++ value, and a C scalar.
/// - Unwrap: a transparent class, as the scalar inside it.
/// - Coerce: a C struct read from memory as "Declared", whose LLVM type puts it
///   in the registers C uses (fields sharing one, floats in their own).
/// - ByVal: a C struct argument in the stack's argument area ("byval").
/// - Indirect: through a pointer to memory the caller owns: a copy, for an
///   argument, or where the result goes ("sret"), for a return.
/// - Unsupported: the target has no rule for it, so the signature is refused.
SPP_EXP_CLS struct spp::codegen::AbiPass {
  enum class Kind { Direct, Unwrap, Coerce, ByVal, Indirect, Unsupported };

  /// How the value crosses, as above.
  Kind How = Kind::Direct;

  /// Its LLVM value type, as S++ has it.
  llvm::Type *Value = nullptr;

  /// Its type in the declaration: a pointer if "ByVal" or "Indirect".
  llvm::Type *Declared = nullptr;

  /// "SExt" or "ZExt" for a small integer the caller extends to its register,
  /// as the target's C convention says, else "None".
  llvm::Attribute::AttrKind Extend = llvm::Attribute::None;

  /// Marked "inreg", which MIPS and 64-bit PowerPC read to tell a struct's
  /// registers from a scalar's.
  bool InReg = false;
};

/// A whole signature in a convention's form: worked out together, as a struct
/// that finds too few registers left goes to memory whole.
SPP_EXP_CLS struct spp::codegen::AbiSignature {
  AbiPass Ret;
  Vec<AbiPass> Params;

  /// Whether the caller passes where the result goes, ahead of the parameters.
  SPP_ATTR_NODISCARD auto ReturnsThroughPointer() const -> bool;

  /// The LLVM types it is declared with, the result pointer included.
  SPP_ATTR_NODISCARD auto ParamTypes() const -> Vec<llvm::Type*>;
  SPP_ATTR_NODISCARD auto ReturnType() const -> llvm::Type*;
};
