module;
#include <spp/macros.hpp>

export module spp.codegen.runtime_checks;
import std;

/// The checks compiled code runs, and the float operations a float check names, by the runtime's numbers. A module of its own, with no "llvm" import, so the passes
/// that recognise a check's abort (plain TUs, "llvm-passes-plain-tu") can name them too.
namespace spp::codegen {
  /// [CHECKED]
  /// The runtime checks the compiler emits. The numbers are
  /// the runtime's own (SPPC_CHECK_* enum), which names each
  /// check in its report.
  SPP_EXP_CLS enum class RuntimeCheck : std::uint32_t {
    Index = 1,
    Conversion = 2,
    GeneratorSend = 3,
    SliceOrder = 4,
    SliceEnd = 5,
    FloatToInt = 6,
    FfiUnwind = 7,
    SignedAdd = 0x10,
    UnsignedAdd = 0x11,
    SignedSub = 0x12,
    UnsignedSub = 0x13,
    SignedMul = 0x14,
    UnsignedMul = 0x15,
    DivideByZero = 0x16,
    RemainderByZero = 0x17,
    SignedDiv = 0x18,
    ShiftDistance = 0x19,
    FloatInvalid = 0x20,
    FloatDivideByZero = 0x21,
    FloatOverflow = 0x22,
    FloatNotFinite = 0x23,
  };

  /// What a float check reports it was computing ("a"; the
  /// runtime names it, beside the width as "b"), as the crash
  /// path cannot format a float to show the operands.
  SPP_EXP_CLS enum class FloatOp : std::uint64_t {
    Add = 1, Sub = 2, Mul = 3, Div = 4, Rem = 5, Sqrt = 6, Convert = 7,
    Exp = 8, Exp2 = 9, Exp10 = 10, Log = 11, Log2 = 12, Log10 = 13, Sin = 14,
    Cos = 15, Tan = 16, Asin = 17, Acos = 18, Atan = 19, Atan2 = 20,
    Sinh = 21, Cosh = 22, Tanh = 23, Pow = 24, Fma = 25,
  };
}
