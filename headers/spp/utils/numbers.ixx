module;
#include <spp/macros.hpp>

export module spp.utils.numbers;
import spp.utils.types;
import llvm;
import std;

namespace spp::utils::numbers {
  /// A sized number type, by its literal suffix: what every other fact about a
  /// suffix here is read from.
  SPP_EXP_CLS struct NumberType {
    StrView Suffix; ///< The literal suffix naming the type ("u8", "f64").
    bool IsFloat = false; ///< Whether the type is a float (else an integer).
    std::uint32_t FixedWidth = 0; ///< The width in bits; 0 for one a pointer wide ("Width").
    bool IsSigned = true; ///< An integer's signedness (a float is signed).

    /// The width in bits: a pointer-sized one's on the target (not the
    /// compiler's host), read when asked, as the target is chosen after
    /// start-up.
    SPP_ATTR_NODISCARD auto Width() const -> std::uint32_t;
  };

  /// The suffix an integer literal written without one takes. The default for
  /// integers is "s32" for the type "S32".
  SPP_EXP_CLS inline constexpr auto kDefaultIntSuffix = StrView("s32");

  /// The suffix a float literal written without one takes. The default for
  /// floats is "f32" for the type "F32".
  SPP_EXP_CLS inline constexpr auto kDefaultFltSuffix = StrView("f32");

  /// The number type a suffix names; null for one that names none (an empty
  /// suffix is no type: see the defaults above).
  SPP_EXP_FUN auto SuffixToType(StrView suffix) -> NumberType const*;

  /// An integer value is held at its type's width, read as the type's
  /// signedness says, like floats. Expected because it can be out of range,
  /// where-as a float signals out of range via its own bits.
  SPP_EXP_CLS using IntResult = Expected<llvm::APInt, Str>;

  /// The width of the integer "type" (its literal suffix); a pointer-sized one
  /// is for the target (not the compiler's host) so defer (0 here). Nothing for
  /// one that is not an integer type.
  SPP_EXP_FUN auto IntegerWidth(StrView type) -> Opt<std::uint32_t>;

  /// Whether the integer "type" (its literal suffix) is signed, so its values'
  /// bits read as two's complement; else they read as unsigned.
  SPP_EXP_FUN auto IsSignedInteger(StrView type) -> bool;

  /// Convert a C++ i64 into a value of the integer "type": its bits at the
  /// type's width, or the value as text if the type cannot hold it.
  SPP_EXP_FUN auto IntToApInt(
    std::int64_t value, StrView type) -> IntResult;

  /// Convert a C++ i64 into an LLVM float type. Uses a simple LLVM cast and the
  /// "round to nearest even" logic (mirrors the runtime "sitofp" intrinsic).
  SPP_EXP_FUN auto IntToApFloat(
    std::int64_t value, StrView type) -> llvm::APFloat;

  /// Convert a C++ string into an LLVM integer type, including a base prefix,
  /// a negative sign, and a type suffix. Optional for non-float text.
  SPP_EXP_FUN auto StrToApInt(
    StrView text, StrView type) -> Opt<IntResult>;

  /// Convert a C++ string into an LLVM float type, including a base prefix, a
  /// negative sign, and a type suffix. Optional for non-float text.
  SPP_EXP_FUN auto StrToApFloat(
    StrView text, StrView type) -> Opt<llvm::APFloat>;

  /// Convert a value of the integer "type" into decimal text, its bits read
  /// as the type's signedness says.
  SPP_EXP_FUN auto ApIntToStr(
    llvm::APInt const &value, StrView type) -> Str;

  /// The shortest decimal text that reads back to exactly this value, with no
  /// exponent; nothing for an infinite or NaN value.
  SPP_EXP_FUN auto ApFloatToStr(
    llvm::APFloat const &value) -> Opt<Str>;

  /// Convert a value of the integer "type" into a C++ u64. Optional for one
  /// that is negative or past the top of the u64 range.
  SPP_EXP_FUN auto ApIntToU64(
    llvm::APInt const &value, StrView type) -> Opt<std::uint64_t>;

  /// The lowest and highest value of the integer "type" (its literal suffix,
  /// "u8", "sz", ...), at the type's width.
  SPP_EXP_FUN auto IntegerBounds(
    StrView type) -> Pair<llvm::APInt, llvm::APInt>;

  /// The lowest and highest finite value of the float "type" (its literal
  /// suffix): the largest, negated for the lowest.
  SPP_EXP_FUN auto FloatBounds(
    StrView type) -> Pair<llvm::APFloat, llvm::APFloat>;

  /// Two values of the integer "type" compared by value, as the type's
  /// signedness reads them.
  SPP_EXP_FUN auto CompareIntegers(
    llvm::APInt const &lhs, llvm::APInt const &rhs, StrView type) -> Ordering;

  /// Two floats of one format compared by value, as IEEE 754 does:
  /// "-0" equals "0", and a NaN is unordered against anything.
  SPP_EXP_FUN auto CompareFloats(
    llvm::APFloat const &lhs, llvm::APFloat const &rhs) -> PartialOrdering;

  /// "op" over two values of the integer "type", as the language does it: the
  /// result if the type can hold it, else the exact result as decimal text.
  /// "op" sees both values extended (by the type's signedness) to twice the
  /// type's width and two bits more, where "+", "-", "*", "sdiv" and "srem"
  /// are exact, so only signed operations are needed.
  SPP_EXP_FUN auto IntegerOp(
    llvm::APInt const &lhs, llvm::APInt const &rhs, StrView type,
    FuncRef<llvm::APInt(llvm::APInt const &, llvm::APInt const &)> op) ->
    IntResult;

  /// A value of the integer type "from" as a value of the integer type "to":
  /// the same value at the new width, or its text if "to" cannot hold it.
  SPP_EXP_FUN auto ConvertInteger(
    llvm::APInt const &value, StrView from, StrView to) -> IntResult;

  /// The "value" shifted left by "count", as the run-time "shl": the bits
  /// shifted past the top are lost.
  SPP_EXP_FUN auto ShiftLeftLogical(
    llvm::APInt const &value, std::uint32_t count) -> llvm::APInt;

  /// The "value" shifted right by "count", as the run-time "lshr": zeros in
  /// at the top, whatever the type's signedness.
  SPP_EXP_FUN auto ShiftRightLogical(
    llvm::APInt const &value, std::uint32_t count) -> llvm::APInt;

  /// The "value" shifted right by "count", as the run-time "ashr": the top bit
  /// copied in, whatever the type's signedness. Past the width it is 0 or all
  /// ones.
  SPP_EXP_FUN auto ShiftRightArithmetic(
    llvm::APInt const &value, std::uint32_t count) -> llvm::APInt;

  /// The format of the float "type" (its literal suffix, the
  /// default for an empty one): IEEE binary16, 32, 64 and 128,
  /// and "f8" as FP8 E4M3 (no infinity, largest 448). Comp-time
  /// float arithmetic is done in it, so it rounds as at run time.
  SPP_EXP_FUN auto FloatSemantics(
    StrView type) -> llvm::fltSemantics const&;
}
