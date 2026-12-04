module;
#include <spp/macros.hpp>

module spp.utils.numbers;
import spp.codegen.llvm_target;
import spp.utils.ice;
import spp.utils.types;
import genex;
import llvm;
import std;

namespace spp::utils::numbers {
  /// Every sized number type.
  static constexpr auto kNumberTypes = std::to_array<NumberType>({
    {"s8", false, 8, true}, {"s16", false, 16, true}, {"s32", false, 32, true}, {"s64", false, 64, true},
    {"s128", false, 128, true}, {"s256", false, 256, true}, {"sz", false, 0, true},
    {"u8", false, 8, false}, {"u16", false, 16, false}, {"u32", false, 32, false}, {"u64", false, 64, false},
    {"u128", false, 128, false}, {"u256", false, 256, false}, {"uz", false, 0, false},
    {"f8", true, 8, true}, {"f16", true, 16, true}, {"f32", true, 32, true}, {"f64", true, 64, true},
    {"f128", true, 128, true},
  });

  /// The integer "type" (its suffix), when it is one.
  static auto IntegerTypeOf(StrView type) -> NumberType const*;

  /// The bits of an integer type ("bits", its width) read back as an exact integer, as the type reads them.
  static auto FromBits(llvm::APInt const &bits, bool is_signed) -> llvm::APInt;

  /// The finite "value" to "digits" significant digits, as a
  /// decimal a literal can hold. "toString" writes a large value
  /// with an exponent, so the point is moved by it instead.
  static auto Plain(
    llvm::APFloat const &value, const unsigned digits)
    -> spp::Str;

  /// The non-zero decimal "plain", as "Plain" writes one, rounded
  /// half up to its first "digits" significant digits.
  static auto RoundDecimal(
    spp::Str const &plain, const unsigned digits)
    -> spp::Str;
}

auto spp::utils::numbers::Plain(
  llvm::APFloat const &value, const unsigned digits)
  -> spp::Str {
  using spp::Str;
  auto buffer = llvm::SmallVector<char, 64>();
  value.toString(buffer, digits, std::numeric_limits<unsigned>::max());
  const auto text = Str(buffer.data(), buffer.size());
  const auto e = text.find_first_of("eE");
  if (e == Str::npos) { return text; }

  const auto is_negative = text.starts_with('-');
  const auto mantissa = text.substr(is_negative ? 1 : 0, e - (is_negative ? 1 : 0));
  const auto point = mantissa.find('.');
  const auto int_digits = point == Str::npos ? mantissa : mantissa.substr(0, point);
  const auto all = int_digits + (point == Str::npos ? Str() : mantissa.substr(point + 1));
  const auto at = static_cast<std::int64_t>(int_digits.size()) + std::stoll(text.substr(e + 1));
  const auto sign = Str(is_negative ? "-" : "");
  const auto size = static_cast<std::int64_t>(all.size());
  if (at <= 0) { return sign + "0." + Str(static_cast<std::size_t>(-at), '0') + all; }
  if (at >= size) { return sign + all + Str(static_cast<std::size_t>(at - size), '0'); }
  return sign + all.substr(0, static_cast<std::size_t>(at)) + "." + all.substr(static_cast<std::size_t>(at));
}

auto spp::utils::numbers::RoundDecimal(
  spp::Str const &plain, const unsigned digits)
  -> spp::Str {
  using spp::Str;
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

auto spp::utils::numbers::FindNumberType(
  const StrView suffix) -> NumberType const* {
  const auto it = genex::find_if(kNumberTypes, [suffix](auto const &t) { return t.Suffix == suffix; });
  return it != kNumberTypes.end() ? &*it : nullptr;
}

auto spp::utils::numbers::WidthOf(
  NumberType const &type) -> std::uint32_t {
  return type.Width != 0 ? type.Width : static_cast<std::uint32_t>(codegen::TargetPointerBits());
}

auto spp::utils::numbers::IntegerWidth(
  const StrView suffix) -> Opt<std::uint32_t> {
  auto const *const type = FindNumberType(suffix);
  return type != nullptr and not type->IsFloat ? Opt(WidthOf(*type)) : Nullopt;
}

auto spp::utils::numbers::IntegerTypeOf(
  const StrView type) -> NumberType const* {
  auto const *const number = FindNumberType(type);
  return number != nullptr and not number->IsFloat ? number : nullptr;
}

auto spp::utils::numbers::Trim(
  llvm::APInt const &value) -> llvm::APInt {
  return value.trunc(std::max(value.getSignificantBits(), 1u));
}

auto spp::utils::numbers::ExactInt(
  const std::int64_t value) -> llvm::APInt {
  return Trim(llvm::APInt(64, static_cast<std::uint64_t>(value), true));
}

auto spp::utils::numbers::ParseInteger(
  const StrView text) -> Opt<llvm::APInt> {
  // The sign, a base prefix, then the digits: read at the width the digits need, one bit more for the sign.
  const auto is_negative = text.starts_with('-');
  auto digits = text.substr(is_negative ? 1 : 0);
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
  const auto is_digit = [radix](const char c) {
    const auto u = static_cast<unsigned char>(c);
    return std::isdigit(u) != 0 ? static_cast<unsigned>(c - '0') < radix : radix == 16 and std::isxdigit(u) != 0;
  };
  if (digits.empty() or not genex::all_of(digits, is_digit)) { return Nullopt; }
  const auto ref = llvm::StringRef(digits.data(), digits.size());
  auto value = llvm::APInt(llvm::APInt::getSufficientBitsNeeded(ref, static_cast<std::uint8_t>(radix)) + 1, ref,
    static_cast<std::uint8_t>(radix));
  if (is_negative) { value.negate(); }
  return Trim(value);
}

auto spp::utils::numbers::IntegerText(
  llvm::APInt const &value) -> Str {
  auto buffer = llvm::SmallVector<char, 40>();
  value.toString(buffer, 10, true);
  return Str(buffer.data(), buffer.size());
}

auto spp::utils::numbers::CompareInts(
  llvm::APInt const &lhs, llvm::APInt const &rhs) -> Ordering {
  const auto [l, r] = Widened(lhs, rhs, 0);
  return l.slt(r) ? Ordering::less : l.sgt(r) ? Ordering::greater : Ordering::equal;
}

auto spp::utils::numbers::Widened(
  llvm::APInt const &lhs, llvm::APInt const &rhs, const unsigned extra) -> Pair<llvm::APInt, llvm::APInt> {
  const auto width = std::max(lhs.getBitWidth(), rhs.getBitWidth()) + extra;
  return {lhs.sext(width), rhs.sext(width)};
}

auto spp::utils::numbers::FromBits(
  llvm::APInt const &bits, const bool is_signed) -> llvm::APInt {
  return Trim(is_signed ? bits : bits.zext(bits.getBitWidth() + 1));
}

/// [CHECKED]
auto spp::utils::numbers::IntegerBounds() -> IntLimitMap const& {
  // Each integer type's range, by its suffix. Read when first asked for, not at start-up: "uz" and "sz" are a pointer
  // wide on the target, which is chosen after that.
  static const auto bounds = [] {
    auto out = IntLimitMap();
    for (auto const &type : kNumberTypes) {
      if (type.IsFloat) { continue; }
      const auto width = WidthOf(type);
      out.emplace(Str(type.Suffix), type.IsSigned
        ? MakePair(Trim(llvm::APInt::getSignedMinValue(width)), Trim(llvm::APInt::getSignedMaxValue(width)))
        : MakePair(ExactInt(0), FromBits(llvm::APInt::getMaxValue(width), false)));
    }
    return out;
  }();
  return bounds;
}

/// [CHECKED]
auto spp::utils::numbers::WrapToInteger(
  llvm::APInt const &value,
  Str const &type)
  -> Opt<llvm::APInt> {
  // The value's low bits, as many as the type has, read back as the type reads them: a signed type's top half is
  // negative. Nothing for a type that is no integer.
  auto const *const number = IntegerTypeOf(type);
  if (number == nullptr) { return Nullopt; }
  return FromBits(value.sextOrTrunc(WidthOf(*number)), number->IsSigned);
}

auto spp::utils::numbers::ShiftLeftLogical(
  llvm::APInt const &value, const std::uint32_t count,
  Str const &type) -> Opt<llvm::APInt> {
  // In the type's width, as the run-time "shl": the bits shifted past the top are lost.
  auto const *const number = IntegerTypeOf(type);
  if (number == nullptr) { return Nullopt; }
  const auto bits = value.sextOrTrunc(WidthOf(*number));
  const auto shifted = count >= bits.getBitWidth() ? llvm::APInt(bits.getBitWidth(), 0) : bits.shl(count);
  return FromBits(shifted, number->IsSigned);
}

auto spp::utils::numbers::ShiftRightLogical(
  llvm::APInt const &value, const std::uint32_t count,
  Str const &type) -> Opt<llvm::APInt> {
  // In the type's width, as the run-time "lshr": zeros in at the top, whatever the sign.
  auto const *const number = IntegerTypeOf(type);
  if (number == nullptr) { return Nullopt; }
  const auto bits = value.sextOrTrunc(WidthOf(*number));
  const auto shifted = count >= bits.getBitWidth() ? llvm::APInt(bits.getBitWidth(), 0) : bits.lshr(count);
  return FromBits(shifted, number->IsSigned);
}

auto spp::utils::numbers::ShiftRightArithmetic(
  llvm::APInt const &value, const std::uint32_t count,
  Str const &type) -> Opt<llvm::APInt> {
  // In the type's width, as the run-time "ashr": the top bit copied in, even for an unsigned type; past the width it
  // is 0 or all ones.
  auto const *const number = IntegerTypeOf(type);
  if (number == nullptr) { return Nullopt; }
  const auto bits = value.sextOrTrunc(WidthOf(*number));
  return FromBits(bits.ashr(std::min(count, bits.getBitWidth() - 1)), number->IsSigned);
}

auto spp::utils::numbers::FloatSemantics(
  Str const &type) -> llvm::fltSemantics const& {
  // An unsuffixed literal is the default float type.
  auto const *const number = FindNumberType(type.empty() ? kDefaultFloatSuffix : StrView(type));
  if (number != nullptr and number->IsFloat) {
    switch (number->Width) {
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

auto spp::utils::numbers::ReadFloat(
  const StrView text, Str const &type) -> llvm::APFloat {
  // Rounded to nearest, ties to even, as a literal is read at
  // run time.
  return llvm::APFloat(FloatSemantics(type), llvm::StringRef(text.data(), text.size()));
}

auto spp::utils::numbers::WriteFloat(
  llvm::APFloat const &value) -> Opt<Str> {
  if (not value.isFinite()) { return Nullopt; }

  // An integer is written exactly, as "to_chars" writes one, so
  // a result equal to the type's largest value is not read past
  // it ("ValidateBounds" compares exact values). Every float too
  // large for its digits to reach the point is one.
  if (value.isInteger()) { return Plain(value, 5000); }

  // Otherwise the fewest significant digits that read back to
  // the value, so one value has one text: found by halving, as
  // more digits never read back less exactly. An "f128" needs
  // at most 36. Each try rounds one text, as "toString" works out
  // a value's exact digits however few it writes: thousands of
  // them for the smallest "f128".
  const auto exact = Plain(value, 40);
  const auto reads_back = [&value, &exact](const unsigned digits) {
    return llvm::APFloat(value.getSemantics(), RoundDecimal(exact, digits)).bitwiseIsEqual(value);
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

auto spp::utils::numbers::LargestFloatText(
  Str const &type) -> Str {
  // An integer, so "WriteFloat" writes every digit.
  return *WriteFloat(llvm::APFloat::getLargest(FloatSemantics(type)));
}

/// [CHECKED]
auto spp::utils::numbers::ToU64(
  llvm::APInt const &value)
  -> Opt<std::uint64_t> {
  if (value.isNegative() or value.getActiveBits() > 64) { return Nullopt; }
  return value.getZExtValue();
}
