module;
#include <spp/macros.hpp>

module spp.utils.numbers;
import spp.codegen.llvm_target;
import spp.utils.ice;
import genex;

namespace spp::utils::numbers {
  /// Every sized number type.
  static constexpr auto kNumberTypes = std::to_array<NumberType>({
    {.Suffix = "s8", .IsFloat = false, .FixedWidth = 8, .IsSigned = true},
    {.Suffix = "s16", .IsFloat = false, .FixedWidth = 16, .IsSigned = true},
    {.Suffix = "s32", .IsFloat = false, .FixedWidth = 32, .IsSigned = true},
    {.Suffix = "s64", .IsFloat = false, .FixedWidth = 64, .IsSigned = true},
    {.Suffix = "s128", .IsFloat = false, .FixedWidth = 128, .IsSigned = true},
    {.Suffix = "s256", .IsFloat = false, .FixedWidth = 256, .IsSigned = true},
    {.Suffix = "sz", .IsFloat = false, .FixedWidth = 0, .IsSigned = true},
    {.Suffix = "u8", .IsFloat = false, .FixedWidth = 8, .IsSigned = false},
    {.Suffix = "u16", .IsFloat = false, .FixedWidth = 16, .IsSigned = false},
    {.Suffix = "u32", .IsFloat = false, .FixedWidth = 32, .IsSigned = false},
    {.Suffix = "u64", .IsFloat = false, .FixedWidth = 64, .IsSigned = false},
    {.Suffix = "u128", .IsFloat = false, .FixedWidth = 128, .IsSigned = false},
    {.Suffix = "u256", .IsFloat = false, .FixedWidth = 256, .IsSigned = false},
    {.Suffix = "uz", .IsFloat = false, .FixedWidth = 0, .IsSigned = false},
    {.Suffix = "f8", .IsFloat = true, .FixedWidth = 8, .IsSigned = true},
    {.Suffix = "f16", .IsFloat = true, .FixedWidth = 16, .IsSigned = true},
    {.Suffix = "f32", .IsFloat = true, .FixedWidth = 32, .IsSigned = true},
    {.Suffix = "f64", .IsFloat = true, .FixedWidth = 64, .IsSigned = true},
    {.Suffix = "f128", .IsFloat = true, .FixedWidth = 128, .IsSigned = true},
  });

  /// The integer "type" (its suffix), when it is one.
  static auto IntegerTypeOf(
    StrView type) -> NumberType const*;

  /// The float "type" (its suffix), when it is one.
  static auto FloatTypeOf(
    StrView type) -> NumberType const*;

  /// The integer "type" (its suffix, the default for an empty one); a compiler
  /// bug for one that names no integer type.
  static auto IntegerSemantics(
    StrView type) -> NumberType const&;

  /// The signed "exact" value as a value of the integer "type": its bits at the
  /// type's width if the type can hold it, else the exact value as decimal
  /// text.
  static auto Fit(
    llvm::APInt const &exact, NumberType const &type) -> IntResult;

  /// The non-zero decimal "plain" (digits and an optional point, no exponent),
  /// rounded half up to its first "digits" significant digits.
  static auto RoundDecimal(
    Str const &plain, unsigned digits) -> Str;
}

/// [CHECKED]
auto spp::utils::numbers::IntegerTypeOf(
  const StrView type) -> NumberType const* {
  const auto number = SuffixToType(type);
  return number != nullptr and not number->IsFloat ? number : nullptr;
}

/// [CHECKED]
auto spp::utils::numbers::FloatTypeOf(
  const StrView type) -> NumberType const* {
  const auto number = SuffixToType(type);
  return number != nullptr and number->IsFloat ? number : nullptr;
}

/// [CHECKED]
SPP_MOD_BEGIN
auto spp::utils::numbers::NumberType::Width() const -> std::uint32_t {
  return FixedWidth != 0
    ? FixedWidth
    : codegen::TargetPointerBits();
}
SPP_MOD_END

/// [CHECKED]
auto spp::utils::numbers::IntegerSemantics(
  const StrView type) -> NumberType const& {
  const auto number = IntegerTypeOf(type.empty() ? kDefaultIntSuffix : type);
  if (number == nullptr) { Ice(std::format("no integer type for the suffix \"{}\"", type)); }
  // cppcheck-suppress nullPointerRedundantCheck
  return *number;
}

/// [CHECKED]
auto spp::utils::numbers::Fit(
  llvm::APInt const &exact, NumberType const &type) -> IntResult {
  // An "exact" value "fits" if it is signed and holds the correct width in
  // bits, or is unsigned and non-negative and holds the correct width in bits.
  const auto width = type.Width();
  const auto fits = type.IsSigned
    ? exact.isSignedIntN(width)
    : not exact.isNegative() and exact.isIntN(width);

  // If it doesn't fit, create a small buffer and store the "exact" number as a
  // string inside the unexpected part.
  if (not fits) {
    auto buffer = llvm::SmallVector<char, 80>();
    exact.toString(buffer, 10, true);
    return Unexpected<Str>(Str(buffer.data(), buffer.size()));
  }

  // Truncate the "exact" value into its correct bit width for uniformity and
  // return it.
  return exact.sextOrTrunc(width);
}

auto spp::utils::numbers::RoundDecimal(
  Str const &plain, const unsigned digits) -> Str {
  const auto is_negative = plain.starts_with('-');
  auto text = plain.substr(is_negative ? 1 : 0);
  const auto point = text.find('.');
  const auto is_digit = [&](const std::size_t i) { return i != point and i < text.size(); };

  // Past the last digit kept; nothing is cut if the text ends first.
  auto cut = text.find_first_not_of("0.");
  for (auto kept = 0u; cut < text.size(); ++cut) {
    if (not is_digit(cut)) { continue; }
    if (kept++ == digits) { break; }
  }
  if (cut >= text.size()) { return plain; }

  // Dropped integer digits still hold their place; dropped fraction
  // digits, the point among them, simply go.
  const auto round_up = text[cut] >= '5';
  if (point == Str::npos or cut < point) {
    const auto end = point == Str::npos ? text.size() : point;
    text = text.substr(0, cut) + Str(end - cut, '0');
  }
  else {
    text.resize(cut);
  }

  // Carry from the last digit kept, which may lengthen the number.
  if (round_up) {
    auto carry = true;
    for (auto i = cut; carry and i > 0;) {
      --i;
      if (not is_digit(i)) { continue; }
      carry = text[i] == '9';
      text[i] = carry ? '0' : static_cast<char>(text[i] + 1);
    }
    if (carry) { text.insert(0, 1, '1'); }
  }

  // A fraction ends at its last non-zero digit, as "toString" writes one.
  if (text.find('.') != Str::npos) {
    text.erase(text.find_last_not_of('0') + 1);
    if (text.ends_with('.')) { text.pop_back(); }
  }
  return (is_negative ? "-" : "") + text;
}

/// [CHECKED]
auto spp::utils::numbers::SuffixToType(
  const StrView suffix) -> NumberType const* {
  const auto it = genex::find_if(kNumberTypes, [suffix](auto const &t) { return t.Suffix == suffix; });
  return it != kNumberTypes.end() ? &*it : nullptr;
}

/// [CHECKED]
auto spp::utils::numbers::IntegerWidth(
  const StrView type) -> Opt<std::uint32_t> {
  const auto number = IntegerTypeOf(type);
  return number != nullptr ? Opt(number->Width()) : Nullopt;
}

/// [CHECKED]
auto spp::utils::numbers::IsSignedInteger(
  const StrView type) -> bool {
  return IntegerSemantics(type).IsSigned;
}

/// [CHECKED]
auto spp::utils::numbers::IntToApInt(
  const std::int64_t value, const StrView type) -> IntResult {
  // Create the "ap_int" of the value, and fit it into the provided type.
  const auto ap_int = llvm::APInt(64, static_cast<std::uint64_t>(value), true);
  return Fit(ap_int, IntegerSemantics(type));
}

/// [CHECKED]
auto spp::utils::numbers::IntToApFloat(
  const std::int64_t value, const StrView type) -> llvm::APFloat {
  // Create the "ap_int" of the value, and push it into the float.
  const auto ap_int = llvm::APInt(64, static_cast<std::uint64_t>(value), true);
  auto ap_flt = llvm::APFloat(FloatSemantics(type));
  ap_flt.convertFromAPInt(ap_int, true, llvm::APFloat::rmNearestTiesToEven);
  return ap_flt;
}

/// [CHECKED]
auto spp::utils::numbers::StrToApInt(
  const StrView text, const StrView type) -> Opt<IntResult> {
  // Determine if this is a negative number, and if so, remove the symbol and
  // set the digits to the rest.
  const auto is_negative = text.starts_with('-');
  auto digits = text.substr(is_negative ? 1 : 0);

  // Radix detection, based on the prefix of the integer string. Supports
  // binary, hex, oct.
  auto radix = 10u;
  if (digits.size() > 2 and digits[0] == '0') {
    switch (digits[1]) {
      case 'x': case 'X': radix = 16; break;
      case 'o': case 'O': radix = 8; break;
      case 'b': case 'B': radix = 2; break;
      default: break;
    }
    if (radix != 10) { digits = digits.substr(2); }
  }

  // Build the APInt. Create a string ref from the parsed digits and inject it,
  // with the radix, into the APInt.
  auto value = llvm::APInt();
  const auto status = llvm::to_integer(
    llvm::StringRef(digits.data(), digits.size()), value, radix);

  // If the conversion failed, return Nullopt because its invalid ie not a int
  // that can be used.
  if (not status) { return Nullopt; }

  // Use a zero extension to fill the bits to the fixed size, and if the "-"
  // negative token was present, negate it.
  value = value.zext(value.getBitWidth() + 1);
  if (is_negative) { value.negate(); }

  // Fit the value into the type and return the APInt inside an optional.
  return Fit(value, IntegerSemantics(type));
}

/// [CHECKED]
auto spp::utils::numbers::StrToApFloat(
  const StrView text, const StrView type) -> Opt<llvm::APFloat> {
  // Build the APFloat using the correct semantics for the type. Create a string
  // ref and inject it into the APFloat, with rounding to even.
  auto value = llvm::APFloat(FloatSemantics(type));
  auto status = value.convertFromString(
    llvm::StringRef(text.data(), text.size()),
    llvm::APFloat::rmNearestTiesToEven);

  // If the conversion failed, return Nullopt because its invalid ie not a float
  // that can be used.
  if (not status) {
    llvm::consumeError(status.takeError());
    return Nullopt;
  }

  // Return the APFloat inside an optional.
  return value;
}

/// [CHECKED]
auto spp::utils::numbers::ApIntToStr(
  llvm::APInt const &value, const StrView type) -> Str {
  // Create a buffer, use the LLVM conversion to the buffer, and copy it into
  // a string.
  auto buffer = llvm::SmallVector<char, 80>();
  value.toString(buffer, 10, IsSignedInteger(type));
  return Str(buffer.data(), buffer.size());
}

/// [CHECKED]
auto spp::utils::numbers::ApFloatToStr(
  llvm::APFloat const &value) -> Opt<Str> {
  // Infinity and NaN have no decimal text.
  if (not value.isFinite()) { return Nullopt; }

  // "digits" significant digits, truncated. Unlimited padding means no exponent
  // unless an integer has more digits than asked for, which never happens here.
  const auto to_text = [&value](const unsigned digits) {
    auto buffer = llvm::SmallVector<char, 64>();
    value.toString(buffer, digits, std::numeric_limits<unsigned>::max());
    auto text = Str(buffer.data(), buffer.size());
    SPP_ASSERT(text.find_first_of("eE") == Str::npos);
    return text;
  };

  // An integer in full: an "f128" has at most ~4933 digits.
  if (value.isInteger()) { return to_text(5000); }

  // Otherwise the fewest digits that read back to the value (an "f128" needs at
  // most 36), binary searched. "toString" is called once, as its cost does not
  // fall with fewer digits; each try rounds that text.
  const auto exact = to_text(40);
  const auto reads_back = [&value, &exact](const unsigned digits) {
    return llvm::APFloat(
      value.getSemantics(), RoundDecimal(exact, digits)).bitwiseIsEqual(value);
  };

  auto lo = 1u;
  auto hi = 40u;
  while (lo < hi) {
    const auto mid = (lo + hi) / 2;
    if (reads_back(mid)) { hi = mid; }
    else { lo = mid + 1; }
  }
  return RoundDecimal(exact, lo);
}

/// [CHECKED]
auto spp::utils::numbers::ApIntToU64(
  llvm::APInt const &value, const StrView type)
  -> Opt<std::uint64_t> {
  if (IsSignedInteger(type) and value.isNegative()) { return Nullopt; }
  if (value.getActiveBits() > 64) { return Nullopt; }
  return value.getZExtValue();
}

/// [CHECKED]
auto spp::utils::numbers::IntegerBounds(
  const StrView type) -> Pair<llvm::APInt, llvm::APInt> {
  // Get the width of the integer semantics, and if signed, using the min and
  // max values, otherwise use 0 and the unsigned max (larger).
  using I = llvm::APInt;
  auto const &semantics = IntegerSemantics(type);
  const auto width = semantics.Width();
  return semantics.IsSigned
    ? MakePair(I::getSignedMinValue(width), I::getSignedMaxValue(width))
    : MakePair(I(width, 0), I::getMaxValue(width));
}

/// [CHECKED]
auto spp::utils::numbers::FloatBounds(
  const StrView type) -> Pair<llvm::APFloat, llvm::APFloat> {
  // Get the semantics of the float, and use the largest negative and largest
  // positive values, as the bounds.
  using F = llvm::APFloat;
  auto const &semantics = FloatSemantics(type);
  return
    MakePair(F::getLargest(semantics, true), F::getLargest(semantics, false));
}

/// [CHECKED]
auto spp::utils::numbers::CompareIntegers(
  llvm::APInt const &lhs, llvm::APInt const &rhs, const StrView type)
  -> Ordering {
  // Do a signed or unsigned 3 way comparison to determine the ordering of the
  // integers.
  const auto is_signed = IsSignedInteger(type);
  const auto less = is_signed ? lhs.slt(rhs) : lhs.ult(rhs);
  const auto greater = is_signed ? lhs.sgt(rhs) : lhs.ugt(rhs);
  return less ? Ordering::less : greater ? Ordering::greater : Ordering::equal;
}

/// [CHECKED]
auto spp::utils::numbers::CompareFloats(
  llvm::APFloat const &lhs, llvm::APFloat const &rhs) -> PartialOrdering {
  // Do a float 3 way comparison to determine the partial ordering of the
  // floats.
  switch (lhs.compare(rhs)) {
    case llvm::APFloat::cmpLessThan: return PartialOrdering::less;
    case llvm::APFloat::cmpEqual: return PartialOrdering::equivalent;
    case llvm::APFloat::cmpGreaterThan: return PartialOrdering::greater;
    case llvm::APFloat::cmpUnordered: return PartialOrdering::unordered;
    default: Ice("unknown APFloat comparison result");
  }
}

/// [CHECKED]
auto spp::utils::numbers::IntegerOp(
  llvm::APInt const &lhs, llvm::APInt const &rhs, const StrView type,
  const FuncRef<llvm::APInt(llvm::APInt const &, llvm::APInt const &)> op)
  -> IntResult {
  // Ensure the integers use the same semantics, and apply the functional
  // operation over them.
  auto const &semantics = IntegerSemantics(type);
  const auto width = semantics.Width();
  SPP_ASSERT(lhs.getBitWidth() == width and rhs.getBitWidth() == width);
  const auto extend = [&semantics, wide = 2 * width + 2](llvm::APInt const &value) {
    return semantics.IsSigned ? value.sext(wide) : value.zext(wide);
  };
  return Fit(op(extend(lhs), extend(rhs)), semantics);
}

/// [CHECKED]
auto spp::utils::numbers::ConvertInteger(
  llvm::APInt const &value, const StrView from, const StrView to) -> IntResult {
  // Extend a value using "from_type" and "to_type", fitting the result into the
  // "from_type."
  auto const &from_type = IntegerSemantics(from);
  auto const &to_type = IntegerSemantics(to);
  const auto wide = from_type.Width() + 1;
  return Fit(from_type.IsSigned ? value.sext(wide) : value.zext(wide), to_type);
}

/// [CHECKED]
auto spp::utils::numbers::ShiftLeftLogical(
  llvm::APInt const &value, const std::uint32_t count) -> llvm::APInt {
  // Safe logical left shift.
  return count >= value.getBitWidth() ? llvm::APInt(value.getBitWidth(), 0) : value.shl(count);
}

/// [CHECKED]
auto spp::utils::numbers::ShiftRightLogical(
  llvm::APInt const &value, const std::uint32_t count) -> llvm::APInt {
  // Safe logical right shift.
  return count >= value.getBitWidth() ? llvm::APInt(value.getBitWidth(), 0) : value.lshr(count);
}

/// [CHECKED]
auto spp::utils::numbers::ShiftRightArithmetic(
  llvm::APInt const &value, const std::uint32_t count) -> llvm::APInt {
  // Safe arithmetic right shift.
  return value.ashr(std::min(count, value.getBitWidth() - 1));
}

auto spp::utils::numbers::FloatSemantics(
  const StrView type) -> llvm::fltSemantics const& {
  // An unsuffixed literal is the default float type.
  const auto number = FloatTypeOf(type.empty() ? kDefaultFltSuffix : type);
  if (number != nullptr) {
    switch (number->Width()) {
      case 8: return llvm::APFloat::Float8E4M3FN();
      case 16: return llvm::APFloat::IEEEhalf();
      case 32: return llvm::APFloat::IEEEsingle();
      case 64: return llvm::APFloat::IEEEdouble();
      case 128: return llvm::APFloat::IEEEquad();
      default: break;
    }
  }
  Ice(std::format("no float format for the type \"{}\"", type));
}
