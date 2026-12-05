module;
#include <spp/macros.hpp>

export module spp.utils.numbers;
import spp.utils.types;
import llvm;
import std;

namespace spp::utils::numbers {
  /// A sized number type, by its literal suffix: what every
  /// other fact about a suffix here is read from.
  SPP_EXP_CLS struct NumberType {
    StrView Suffix;
    bool IsFloat = false;

    /// In bits; 0 for the pointer-sized integers ("sz", "uz"),
    /// as wide as a pointer on the target ("WidthOf").
    std::uint32_t Width = 0;

    /// An integer's signedness (a float is signed).
    bool IsSigned = true;
  };

  /// The suffix a literal written without one takes.
  SPP_EXP_CLS inline constexpr auto kDefaultIntegerSuffix = StrView("s32");
  SPP_EXP_CLS inline constexpr auto kDefaultFloatSuffix = StrView("f32");

  /// The number type a suffix names; null for one that names
  /// none (an empty suffix is no type: see the defaults above).
  SPP_EXP_FUN auto FindNumberType(StrView suffix) -> NumberType const*;

  /// The type's width in bits, a pointer-sized one's on the
  /// target (not the compiler's host).
  SPP_EXP_FUN auto WidthOf(NumberType const &type) -> std::uint32_t;

  /// The width of the integer type "suffix"; nothing for one
  /// that is not an integer type.
  SPP_EXP_FUN auto IntegerWidth(StrView suffix) -> Opt<std::uint32_t>;

  /// Integers are exact: a signed "APInt" as narrow as its value allows (at least one bit), whatever the type's width,
  /// so comp-time arithmetic never wraps on the way and an out-of-range result shows its true value. One value is one
  /// width and one bit pattern ("Trim"): its identity. The type's width applies where the language says so (wrapping,
  /// shifts, "~", codegen).
  SPP_EXP_FUN auto Trim(llvm::APInt const &value) -> llvm::APInt;

  /// The exact integer "value".
  SPP_EXP_FUN auto ExactInt(std::int64_t value) -> llvm::APInt;

  /// The exact integer "text" spells ("[-]digits", with a "0x", "0o" or "0b" prefix for another base); nothing for text
  /// that is no integer.
  SPP_EXP_FUN auto ParseInteger(StrView text) -> Opt<llvm::APInt>;

  /// An exact integer in decimal ("-12").
  SPP_EXP_FUN auto IntegerText(llvm::APInt const &value) -> Str;

  /// Two exact integers compared by value (their widths may differ).
  SPP_EXP_FUN auto CompareInts(llvm::APInt const &lhs, llvm::APInt const &rhs) -> Ordering;

  /// Two exact integers sign-extended to one width, "extra" bits wider than the wider: room for an operation's exact
  /// result ("+", "-": 1 bit; "*": the other's width).
  SPP_EXP_FUN auto Widened(
    llvm::APInt const &lhs, llvm::APInt const &rhs, unsigned extra) -> Pair<llvm::APInt, llvm::APInt>;

  /// The lowest and highest value of each integer type, by
  /// its literal suffix ("u8", "sz", ...), exact.
  SPP_EXP_CLS using IntLimitMap = Map<Str, Pair<llvm::APInt, llvm::APInt>>;
  SPP_EXP_FUN auto IntegerBounds() -> IntLimitMap const&;

  /// The "value" within the range of the integer "type"
  /// (its literal suffix), as the same bits read back.
  /// Nothing for an unknown type.
  SPP_EXP_FUN auto WrapToInteger(
    llvm::APInt const &value, Str const &type) -> Opt<llvm::APInt>;

  /// The "value" shifted left by "count" as the bits of the
  /// integer "type" (its literal suffix): the bits shifted past
  /// the top are lost, as the run-time ones are.
  /// Nothing for an unknown type.
  SPP_EXP_FUN auto ShiftLeftLogical(
    llvm::APInt const &value, std::uint32_t count, Str const &type) -> Opt<llvm::APInt>;

  /// The "value" shifted right by "count" as the bits of the
  /// integer "type" (its literal suffix): a logical shift, zeros
  /// in at the top whatever the sign, as the run-time one is.
  /// Nothing for an unknown type.
  SPP_EXP_FUN auto ShiftRightLogical(
    llvm::APInt const &value, std::uint32_t count, Str const &type) -> Opt<llvm::APInt>;

  /// The "value" shifted right by "count" as the bits of the
  /// integer "type" (its literal suffix): an arithmetic shift,
  /// the top bit copied in whatever the type's signedness, as
  /// the run-time one is. Past the width it is 0 or all ones.
  /// Nothing for an unknown type.
  SPP_EXP_FUN auto ShiftRightArithmetic(
    llvm::APInt const &value, std::uint32_t count, Str const &type) -> Opt<llvm::APInt>;

  /// The format of the float "type" (its literal suffix): IEEE
  /// binary16, 32, 64 and 128, and "f8" as FP8 E4M3 (no infinity,
  /// largest 448). Comp-time float arithmetic is done in it, so
  /// it rounds as at run time.
  SPP_EXP_FUN auto FloatSemantics(
    Str const &type) -> llvm::fltSemantics const&;

  /// "text" ("[-]digits[.digits]") as the nearest value of the
  /// float "type", rounded as the literal is at run time.
  SPP_EXP_FUN auto ReadFloat(
    StrView text, Str const &type) -> llvm::APFloat;

  /// "value" as a decimal "[-]digits[.digits]" that reads back to
  /// it ("-0" for negative zero). Nothing when it is not finite.
  SPP_EXP_FUN auto WriteFloat(
    llvm::APFloat const &value) -> Opt<Str>;

  /// The largest finite value of the float "type", written exactly (an integer: 4,933 digits for an "f128"). For
  /// the out-of-range error, which shows the range.
  SPP_EXP_FUN auto LargestFloatText(Str const &type) -> Str;

  /// The exact integer "value" as a "u64", when it is one: nothing when it is negative or past the top of the range.
  SPP_EXP_FUN auto ToU64(
    llvm::APInt const &value) -> Opt<std::uint64_t>;
}
