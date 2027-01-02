#include "test_macros.hpp"

import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.lex.tokens;
import spp.utils.interner;
import spp.utils.numbers;

// A comp value's identity is a tree ("scopes::CompKey"), interned as it is ("InternCompKey"), and read, rewritten and
// folded without an ast ("scopes::comp_key"): an operation over a comp parameter is substituted and folded at any depth,
// as a type's arguments are.

namespace {
  using spp::analyse::scopes::CompId;
  using spp::analyse::scopes::CompKey;
  using spp::analyse::scopes::FoldCompValues;
  using spp::analyse::scopes::GenericSubst;
  using spp::analyse::scopes::InternCompKey;
  using spp::analyse::scopes::ParamTypeId;
  using spp::analyse::scopes::TypeIdWord;
  using spp::analyse::scopes::SubstituteCompId;
  using enum spp::lex::SppTokenType;
  using Kind = CompKey::Part;
  using Node = spp::Opt<CompKey>;

  auto Int(const std::int64_t value, spp::Str const &suffix) -> CompKey {
    return CompKey::OfInt(spp::utils::numbers::IntToApInt(value, suffix).value(), suffix);
  }

  auto Bool(const bool value) -> CompKey { return CompKey::OfBool(value); }

  /// A float value written as a decimal, in the format of the type "suffix" spells (the nearest value there).
  auto Float(spp::Str const &text, spp::Str const &suffix) -> CompKey {
    return CompKey::OfFloat(spp::utils::numbers::StrToApFloat(text, suffix).value(), suffix);
  }

  /// The value of "num / den" in the format of the type "suffix" spells: the exact quotient (to 400 places, by long
  /// division), rounded once.
  auto Float(const std::int64_t num, const std::int64_t den, spp::Str const &suffix) -> CompKey {
    const auto negative = (num < 0) != (den < 0) and num != 0;
    const auto n = static_cast<std::uint64_t>(num < 0 ? -num : num);
    const auto d = static_cast<std::uint64_t>(den < 0 ? -den : den);
    auto text = spp::Str(negative ? "-" : "") + std::to_string(n / d) + ".";
    auto rem = n % d;
    for (auto i = 0; i < 400; ++i) {
      rem *= 10;
      text += static_cast<char>('0' + rem / d);
      rem %= d;
    }
    return Float(text, suffix);
  }

  auto Param(const std::uint64_t id) -> CompKey { return CompKey::OfParam(id); }

  /// A comp pack's list, a tuple value and an operation, their parts interned as a node's are.
  auto Pack(spp::Vec<CompKey> const &elems) -> CompKey {
    auto kids = spp::Vec<CompId>();
    for (auto const &elem : elems) { kids.push_back(InternCompKey(CompKey(elem))); }
    return CompKey::OfPack(std::move(kids));
  }

  auto Tuple(spp::Vec<CompKey> const &elems) -> CompKey {
    auto kids = spp::Vec<CompId>();
    for (auto const &elem : elems) { kids.push_back(InternCompKey(CompKey(elem))); }
    return CompKey::OfTuple(std::move(kids));
  }

  auto Op(CompKey const &lhs, const spp::lex::SppTokenType op, CompKey const &rhs) -> CompKey {
    return CompKey::OfOp(op, InternCompKey(CompKey(lhs)), InternCompKey(CompKey(rhs)));
  }

  /// A substitution binding each comp parameter in "bound" ("GenericSubst::Bind"); one bound to a pack's list is a pack.
  auto Subst(spp::Map<std::uint64_t, CompKey> const &bound) -> GenericSubst {
    auto subst = GenericSubst();
    for (auto const &[id, value] : bound) { subst.Bind(id, InternCompKey(CompKey(value))); }
    return subst;
  }

  /// "node"'s identity ("InternCompKey").
  auto Id(CompKey const &node) -> CompId { return InternCompKey(CompKey(node)); }

  /// "node"'s identity with each parameter in "bound" replaced ("SubstituteCompId"), one bound to a list spread.
  auto Rewrite(
    CompKey const &node, spp::Map<std::uint64_t, CompKey> const &bound) -> CompId {
    return SubstituteCompId(Id(node), Subst(bound));
  }
}

TEST(TestCompKey, test_interning_is_by_structure) {
  // The same tree, built twice, is one identity.
  EXPECT_EQ(InternCompKey(Op(Param(1), TK_ADD, Int(1, "uz"))), InternCompKey(Op(Param(1), TK_ADD, Int(1, "uz"))));
  EXPECT_EQ(InternCompKey(Pack({})), InternCompKey(Pack({})));

  // The parts are interned, so a tree built twice shares its parts: equality reads one pointer per part.
  EXPECT_EQ(Op(Param(1), TK_ADD, Int(1, "uz")).Kids, Op(Param(1), TK_ADD, Int(1, "uz")).Kids);

  // A value and a parameter of the same number are different parts, not different spellings.
  EXPECT_NE(InternCompKey(Int(5, "")), InternCompKey(Param(5)));

  // A value is its number and its type: the same number of another type, or unsuffixed, is another value, and a bool is
  // never an integer.
  EXPECT_EQ(InternCompKey(Int(5, "uz")), InternCompKey(Int(5, "uz")));
  EXPECT_NE(InternCompKey(Int(5, "uz")), InternCompKey(Int(5, "u8")));
  EXPECT_NE(InternCompKey(Int(5, "uz")), InternCompKey(Int(5, "")));
  EXPECT_NE(InternCompKey(Int(1, "")), InternCompKey(Bool(true)));
  EXPECT_NE(InternCompKey(Bool(true)), InternCompKey(Bool(false)));

  // An operator has fixed arity, so the grouping is the shape of the tree.
  const auto a = Param(1);
  const auto b = Param(2);
  const auto c = Param(3);
  EXPECT_NE(InternCompKey(Op(Op(a, TK_ADD, b), TK_MUL, c)), InternCompKey(Op(a, TK_ADD, Op(b, TK_MUL, c))));

  // Members and opaque spellings are part of the tree too. A member's owner is a real type's word: interning reads
  // it ("CompKey::Named", "CompKey::HasSelf").
  const auto t7 = TypeIdWord(ParamTypeId(7));
  const auto t8 = TypeIdWord(ParamTypeId(8));
  const auto n = spp::utils::Intern("n");
  const auto m = spp::utils::Intern("m");
  EXPECT_NE(InternCompKey(CompKey::OfMember(t7, n)), InternCompKey(CompKey::OfMember(t8, n)));
  EXPECT_NE(InternCompKey(CompKey::OfMember(t7, n)), InternCompKey(CompKey::OfMember(t7, m)));
}

TEST(TestCompKey, test_fold_values) {
  EXPECT_EQ(FoldCompValues(TK_ADD, Int(2, "uz"), Int(3, "uz")), Int(5, "uz"));
  EXPECT_EQ(FoldCompValues(TK_SUB, Int(2, "s32"), Int(3, "s32")), Int(-1, "s32"));
  EXPECT_EQ(FoldCompValues(TK_MUL, Int(2, ""), Int(3, "uz")), Int(6, "uz"));
  EXPECT_EQ(FoldCompValues(TK_ADD, Int(2, "u8"), Int(3, "uz")), spp::Nullopt);
  EXPECT_EQ(FoldCompValues(TK_DIV, Int(2, "uz"), Int(0, "uz")), spp::Nullopt);
  EXPECT_EQ(FoldCompValues(TK_REM, Int(7, "uz"), Int(4, "uz")), Int(3, "uz"));
  // A shift as wide as its type does not fold, as a folded call raises it (E91).
  EXPECT_EQ(FoldCompValues(TK_BIT_SHL, Int(1, "u8"), Int(8, "u8")), spp::Nullopt);
  EXPECT_EQ(FoldCompValues(TK_BIT_SHL, Int(1, "u8"), Int(7, "u8")), Int(128, "u8"));
  EXPECT_EQ(FoldCompValues(TK_BIT_SHL, Int(3, "uz"), Int(2, "u32")), Int(12, "uz"));
  EXPECT_EQ(FoldCompValues(TK_BIT_SHR, Int(8, "uz"), Int(2, "uz")), Int(2, "uz"));
  EXPECT_EQ(FoldCompValues(TK_LT, Int(1, "uz"), Int(2, "uz")), Bool(true));
  EXPECT_EQ(FoldCompValues(TK_EQ, Bool(true), Bool(false)), Bool(false));
  EXPECT_EQ(FoldCompValues(TK_BIT_XOR, Bool(true), Bool(false)), Bool(true));
  EXPECT_EQ(FoldCompValues(TK_BIT_IOR, Bool(false), Bool(false)), Bool(false));
  EXPECT_EQ(FoldCompValues(TK_BIT_AND, Bool(true), Bool(true)), Bool(true));
  EXPECT_EQ(FoldCompValues(TK_ADD, Bool(true), Bool(false)), spp::Nullopt);
  EXPECT_EQ(FoldCompValues(TK_EQ, Bool(true), Int(1, "")), spp::Nullopt);

  // Past 64 bits, at a "u128"'s width.
  const auto big = spp::utils::numbers::StrToApInt("18446744073709551616", "u128")->value();
  EXPECT_EQ(
    FoldCompValues(TK_MUL, CompKey::OfInt(big, "u128"), Int(2, "u128")),
    CompKey::OfInt(spp::utils::numbers::StrToApInt("36893488147419103232", "u128")->value(), "u128"));
}

TEST(TestCompKey, test_float_values_are_their_values_in_format) {
  // A float is its value in its type's format: however it is spelled or reached, one value is one identity.
  EXPECT_EQ(InternCompKey(Float("1.5", "f64")), InternCompKey(Float("1.50", "f64")));
  EXPECT_EQ(InternCompKey(Float(1, 3, "f64")), InternCompKey(Float(2, 6, "f64")));
  EXPECT_EQ(InternCompKey(Float(3, 2, "f64")), InternCompKey(Float("1.5", "f64")));

  // "-0.0" is its own value, as it is at run time.
  EXPECT_NE(InternCompKey(Float("-0.0", "f64")), InternCompKey(Float("0.0", "f64")));

  // Its type is part of it, and a float is never an integer of the same number.
  EXPECT_NE(InternCompKey(Float(3, 2, "f64")), InternCompKey(Float(3, 2, "f32")));
  EXPECT_NE(InternCompKey(Float(2, 1, "")), InternCompKey(Int(2, "")));
  EXPECT_NE(InternCompKey(Float(1, 3, "f64")), InternCompKey(Float(1, 4, "f64")));
}

TEST(TestCompKey, test_fold_float_values) {
  // A float folds in its type's format, as at run time: a third is the double nearest it, three of those are one,
  // and "0.1 + 0.2" is not "0.3". An "f128" is no different, only nearer.
  const auto third = Float(3333333333333333, 10000000000000000, "f64");
  EXPECT_EQ(FoldCompValues(TK_DIV, Float(1, 1, "f64"), Float(3, 1, "f64")), third);
  EXPECT_EQ(FoldCompValues(TK_DIV, Float(2, 1, "f64"), Float(6, 1, "f64")), third);
  EXPECT_EQ(FoldCompValues(TK_MUL, Float(1, 3, "f64"), Float(3, 1, "f64")), Float(1, 1, "f64"));
  EXPECT_EQ(
    FoldCompValues(TK_ADD, Float(1, 10, "f64"), Float(2, 10, "f64")),
    Float(30000000000000004, 100000000000000000, "f64"));
  EXPECT_EQ(
    FoldCompValues(TK_DIV, Float(1, 1, "f128"), Float(3, 1, "f128")),
    Float("0.3333333333333333333333333333333333", "f128"));
  EXPECT_EQ(
    FoldCompValues(TK_ADD, Float(1, 10, "f128"), Float(2, 10, "f128")),
    Float("0.30000000000000000000000000000000004", "f128"));
  EXPECT_EQ(FoldCompValues(TK_SUB, Float(1, 2, "f32"), Float(3, 4, "f32")), Float(-1, 4, "f32"));
  EXPECT_EQ(FoldCompValues(TK_DIV, Float(1, 1, "f64"), Float(0, 1, "f64")), spp::Nullopt);

  // An unsuffixed side takes the other side's type; two types do not mix, nor do a float and an integer.
  EXPECT_EQ(FoldCompValues(TK_MUL, Float(3, 2, "f64"), Float(2, 1, "")), Float(3, 1, "f64"));
  EXPECT_EQ(FoldCompValues(TK_ADD, Float(1, 1, "f32"), Float(1, 1, "f64")), spp::Nullopt);
  EXPECT_EQ(FoldCompValues(TK_ADD, Float(1, 1, "f64"), Int(1, "")), spp::Nullopt);

  // A float remainder folds, as "float_rem" does.
  EXPECT_EQ(FoldCompValues(TK_REM, Float(7, 1, "f64"), Float(2, 1, "f64")), Float(1, 1, "f64"));

  // Comparisons fold to bools, on the values the operands stand for.
  EXPECT_EQ(FoldCompValues(TK_LT, Float(1, 3, "f64"), Float(34, 100, "f64")), Bool(true));
  EXPECT_EQ(FoldCompValues(TK_EQ, Float(1, 3, "f64"), Float(2, 6, "f64")), Bool(true));
  EXPECT_EQ(FoldCompValues(TK_NE, Float(1, 3, "f64"), Float(333, 1000, "f64")), Bool(true));
}

TEST(TestCompKey, test_rewrite_folds_a_float_operation) {
  // "x * 2.0" with "x" bound to "1.5" is "3.0"; "x / 3.0" with "x" bound to "1.0" is the double nearest a third.
  EXPECT_EQ(Rewrite(Op(Param(1), TK_MUL, Float(2, 1, "f64")), {{1, Float(3, 2, "f64")}}), Id(Float(3, 1, "f64")));
  EXPECT_EQ(
    Rewrite(Op(Param(1), TK_DIV, Float(3, 1, "f64")), {{1, Float(1, 1, "f64")}}),
    Id(Float(3333333333333333, 10000000000000000, "f64")));
}

TEST(TestCompKey, test_rewrite_inside_an_operation) {
  EXPECT_EQ(
    Rewrite(Op(Op(Param(1), TK_ADD, Int(1, "uz")), TK_MUL, Int(2, "uz")), {{1, Int(3, "uz")}}),
    Id(Int(8, "uz")));
  EXPECT_EQ(Rewrite(Op(Param(1), TK_ADD, Param(2)), {{1, Int(3, "uz")}}), Id(Op(Int(3, "uz"), TK_ADD, Param(2))));
  EXPECT_EQ(
    Rewrite(Pack({Param(1), Op(Param(1), TK_ADD, Int(1, "uz"))}), {{1, Int(1, "uz")}}),
    Id(Pack({Int(1, "uz"), Int(2, "uz")})));
}

TEST(TestCompKey, test_rewrite_spreads_a_pack) {
  EXPECT_EQ(
    Rewrite(Pack({Int(0, "uz"), Param(7)}), {{7, Pack({Int(1, "uz"), Int(2, "uz")})}}),
    Id(Pack({Int(0, "uz"), Int(1, "uz"), Int(2, "uz")})));
}

// A parameter bound to a tuple value is one element: only a pack's list is spread (the comp identity split).
TEST(TestCompKey, test_rewrite_keeps_a_tuple_value_whole) {
  EXPECT_EQ(
    Rewrite(Pack({Int(0, "uz"), Param(7)}), {{7, Tuple({Int(1, "uz"), Int(2, "uz")})}}),
    Id(Pack({Int(0, "uz"), Tuple({Int(1, "uz"), Int(2, "uz")})})));
  EXPECT_NE(Id(Pack({Int(1, "uz")})), Id(Tuple({Int(1, "uz")})));
}

// An operation over a comp parameter, nested, in a return type: each instantiation reads it with its own binding.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_nested_operation_in_a_return_type, R"(
  cls A[cmp n: USize] { }
  fun f[cmp n: USize]() -> A[(n + 1_uz) * 2_uz] { ret A[(n + 1_uz) * 2_uz]() }
  fun g() -> Void {
    let x: A[4_uz] = f[1_uz]()
    let y: A[6_uz] = f[2_uz]()
  }
)");

// A comp default that is an operation over an earlier parameter is read with that parameter bound.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_operation_comp_default, R"(
  cls A[cmp n: USize] { }
  fun f[cmp n: USize, cmp m: USize = n * 2_uz]() -> A[m] { ret A[m]() }
  fun g() -> Void {
    let x: A[6_uz] = f[3_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_shift_in_a_return_type, R"(
  cls A[cmp n: USize] { }
  fun f[cmp n: USize]() -> A[n << 2_u32] { ret A[n << 2_u32]() }
  fun g() -> Void {
    let x: A[12_uz] = f[3_uz]()
  }
)");

// A float comp argument is its exact value: spellings of one value are one type.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_float_spellings_are_one_type, R"(
  cls A[cmp x: F64] { }
  fun g() -> Void {
    let a: A[1.5_f64] = A[1.50_f64]()
    let b: A[0.75_f64] = A[0.5_f64 + 0.25_f64]()
  }
)");

// A value with no finite decimal is still one value: a third, however it is reached.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_float_fraction_is_one_type, R"(
  cls A[cmp x: F64] { }
  fun g() -> Void {
    let a: A[1.0_f64 / 3.0_f64] = A[2.0_f64 / 6.0_f64]()
  }
)");

// An operation over a float comp parameter folds with the parameter bound.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_float_operation_over_a_parameter, R"(
  cls A[cmp x: F64] { }
  fun f[cmp x: F64]() -> A[x * 2.0_f64] { ret A[x * 2.0_f64]() }
  fun g() -> Void {
    let a: A[3.0_f64] = f[1.5_f64]()
  }
)");

// A third reached through a substitution is the written third: the instance is rebuilt as "1.0 / 3.0", which folds
// back to the same value, where a decimal cut short would be another type.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_float_fraction_through_a_substitution, R"(
  cls A[cmp x: F64] { }
  fun f[cmp x: F64]() -> A[x / 3.0_f64] { ret A[x / 3.0_f64]() }
  fun g() -> Void {
    let a: A[2.0_f64 / 6.0_f64] = f[1.0_f64]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKey,
  test_invalid_different_float_values_are_different_types,
  SppTypeMismatchError, R"(
  cls A[cmp x: F64] { }
  fun g() -> Void {
    let a: A[1.0_f64 / 3.0_f64] = A[0.333_f64]()
    std::mem::ops::drop(a)
  }
)");

// A char comp argument is its value, however it is escaped: one type, as the literals are equal. (A string cannot be
// one: its type is a borrow, E2.)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_escaped_char_spellings_are_one_type, R"(
  cls A[cmp c: Char] { }
  fun g() -> Void {
    let a: A['A'] = A['\x41']()
    let b: A['\n'] = A['\x0a']()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKey,
  test_invalid_different_char_values_are_different_types,
  SppTypeMismatchError, R"(
  cls A[cmp c: Char] { }
  fun g() -> Void {
    let a: A['A'] = A['\x42']()
    std::mem::ops::drop(a)
  }
)");

// A comparison folds to a bool comp argument.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_comparison_folds_to_a_bool, R"(
  cls C[cmp b: Bool] { }
  fun f[cmp n: USize]() -> C[n == 1_uz] { ret C[n == 1_uz]() }
  fun g() -> Void {
    let x: C[true] = f[1_uz]()
    let y: C[false] = f[2_uz]()
  }
)");

// A pack element that is an operation over a parameter is folded with the rest of the pack.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_operation_as_a_pack_element, R"(
  cls P[cmp ..ns: USize] { }
  fun f[cmp n: USize]() -> P[n, n + 1_uz] { ret P[n, n + 1_uz]() }
  fun g() -> Void {
    let x: P[1_uz, 2_uz] = f[1_uz]()
  }
)");

// A class's comp default that is an operation is keyed by the value it folds to, so the defaulted and the written
// spellings are one type.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_class_operation_comp_default_keys_as_its_value, R"(
  cls B[cmp n: USize, cmp m: USize = n + 1_uz] { }
  fun g() -> Void {
    let b: B[1_uz] = B[1_uz, 2_uz]()
  }
)");

// A constant named through "Self" in a type's comp argument is the constant of the type it was written in, read
// wherever the type is used: here through a receiver, from a block whose own "Self::n" is another value.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_a_return_type_read_through_a_receiver, R"(
  cls A[cmp n: USize] { }
  cls Buf { }
  sup Buf {
    !public cmp n: USize = 4_uz
    !public fun make(&self) -> A[Self::n] { ret A[Self::n]() }
  }
  cls Other { }
  sup Other {
    !public cmp n: USize = 8_uz
    !public fun read(&self, b: &Buf) -> Void {
      let x: A[4_uz] = b.make()
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKey,
  test_invalid_self_member_in_a_return_type_is_not_the_callers,
  SppTypeMismatchError, R"(
  cls A[cmp n: USize] { }
  cls Buf { }
  sup Buf {
    !public cmp n: USize = 4_uz
    !public fun make(&self) -> A[Self::n] { ret A[Self::n]() }
  }
  cls Other { }
  sup Other {
    !public cmp n: USize = 8_uz
    !public fun read(&self, b: &Buf) -> Void {
      let x: A[8_uz] = b.make()
      std::mem::ops::drop(x)
    }
  }
)");

// The same through a generic owner: each instantiation reads its own block's constant.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_a_return_type_on_a_generic_owner, R"(
  cls A[cmp n: USize] { }
  cls Box[T] { }
  sup [T] Box[T] {
    !public cmp n: USize = 2_uz
    !public fun make(&self) -> A[Self::n] { ret A[Self::n]() }
  }
  fun f(b: &Box[S32]) -> Void {
    let x: A[2_uz] = b.make()
  }
)");

// A method's mock is typed from outside its block (pre-processing), so "Self"
// in a parameter's comp argument is its owner.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_a_method_value_parameter, R"(
  cls A[cmp n: USize] { }
  cls Buf { }
  sup Buf {
    !public cmp n: USize = 4_uz
    !public fun take(&self, a: A[Self::n]) -> Void { }
  }
  fun apply(f: std::function::FunRef[(&Buf, A[4_uz]), Void], b: &Buf) -> Void { f(b, A[4_uz]()) }
  fun g(b: Buf) -> Void {
    apply(Buf::take, &b)
  }
)");

// A "sup" block's type alias naming "Self::n", used from outside the block.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_a_sup_type_alias, R"(
  cls A[cmp n: USize] { }
  cls Buf { }
  sup Buf {
    !public cmp n: USize = 4_uz
    !public type Four = A[Self::n]
  }
  fun g() -> Void {
    let x: Buf::Four = A[4_uz]()
  }
)");

// A default naming "Self::n", carried to a call made from a block whose own "Self::n" is another value.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_a_default_read_at_the_call, R"(
  cls A[cmp n: USize] { }
  cls Buf { }
  sup Buf {
    !public cmp n: USize = 4_uz
    !public fun take(&self, a: A[Self::n] = A[Self::n]()) -> A[Self::n] { ret a }
  }
  cls Other { }
  sup Other {
    !public cmp n: USize = 8_uz
    !public fun read(&self, b: &Buf) -> Void {
      let x: A[4_uz] = b.take()
    }
  }
)");

// A comp default named through "Self" on a generic owner, by identity.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_comp_default_on_a_generic_owner, R"(
  cls A[cmp n: USize] { }
  cls Box[T] { }
  sup [T] Box[T] {
    !public cmp k: USize = 3_uz
    !public fun pick[cmp m: USize = Self::k](&self) -> A[m] { ret A[m]() }
  }
  fun f(b: &Box[S32]) -> Void {
    let x: A[3_uz] = b.pick()
  }
)");

// A constant whose value names its generic block's parameter ("k + 1_uz") has no value of its own: it is read where an
// instantiation binds the parameter, each instantiation its own value.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_depending_on_the_owners_parameter, R"(
  cls A[cmp n: USize] { }
  cls Box[cmp k: USize] { }
  sup [cmp k: USize] Box[k] {
    !public cmp n: USize = k + 1_uz
    !public fun make(&self) -> A[Self::n] { ret A[Self::n]() }
  }
  fun f(b: &Box[3_uz], c: &Box[5_uz]) -> Void {
    let x: A[4_uz] = b.make()
    let y: A[6_uz] = c.make()
  }
)");

// The same constant named directly through each instantiation, and borrowed (a comparison takes its operands by
// borrow, and a folded constant has no storage of its own).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_generic_sup_constant_naming_the_blocks_parameter, R"(
  cls A[cmp n: USize] { }
  cls Box[cmp k: USize] { }
  sup [cmp k: USize] Box[k] {
    !public cmp n: USize = k + 1_uz
  }
  fun f() -> Bool {
    let x: A[4_uz] = A[Box[3_uz]::n]()
    ret Box[3_uz]::n == 4_uz and Box[5_uz]::n == 6_uz
  }
)");

// The integer comparisons and shifts fold to values in a return type, each instantiation with its own binding.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_integer_comparisons_and_shifts_fold, R"(
  cls A[cmp n: USize] { }
  cls C[cmp b: Bool] { }
  fun f[cmp n: USize]() -> A[n << 2_u32] { ret A[n << 2_u32]() }
  fun h[cmp n: USize]() -> A[n >> 1_u32] { ret A[n >> 1_u32]() }
  fun k[cmp n: USize]() -> C[n != 1_uz] { ret C[n != 1_uz]() }
  fun k2[cmp n: USize]() -> C[n <= 1_uz] { ret C[n <= 1_uz]() }
  fun k3[cmp n: USize]() -> C[n >= 1_uz] { ret C[n >= 1_uz]() }
  fun g() -> Void {
    let x: A[12_uz] = f[3_uz]()
    let y: A[2_uz] = h[4_uz]()
    let z: C[true] = k[2_uz]()
    let w: C[false] = k2[2_uz]()
    let v: C[true] = k3[2_uz]()
  }
)");

// Bool inequality and the float orderings fold to bool comp arguments.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_bool_and_float_comparisons_fold, R"(
  cls C[cmp b: Bool] { }
  fun k[cmp b: Bool]() -> C[b != true] { ret C[b != true]() }
  fun f1[cmp x: F64]() -> C[x <= 1.0_f64] { ret C[x <= 1.0_f64]() }
  fun f2[cmp x: F64]() -> C[x > 1.0_f64] { ret C[x > 1.0_f64]() }
  fun f3[cmp x: F64]() -> C[x >= 1.0_f64] { ret C[x >= 1.0_f64]() }
  fun g() -> Void {
    let a: C[true] = k[false]()
    let b: C[false] = f1[2.0_f64]()
    let c: C[true] = f2[2.0_f64]()
    let d: C[true] = f3[1.0_f64]()
  }
)");

// "and" over comp bools folds like the comparisons do.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_logical_and_in_a_comp_argument, R"(
  cls C[cmp b: Bool] { }
  fun g() -> Void {
    let x: C[true and false] = C[false]()
  }
)");

// A class attribute's type may name a constant of the class through "Self".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_self_member_in_an_attribute_type, R"(
  cls A[cmp n: USize] { }
  cls X { !public a: A[Self::n] }
  sup X { !public cmp n: USize = 4_uz }
  fun g() -> Void {
    let x = X(a=A[4_uz]())
  }
)");

// The attribute's type "A[Self::n]" is checked as "A[4_uz]" even before anything else makes that instance.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKey,
  test_invalid_self_member_in_an_attribute_type_mismatch,
  SppTypeMismatchError, R"(
  cls A[cmp n: USize] { }
  cls X { !public a: A[Self::n] }
  sup X { !public cmp n: USize = 4_uz }
  fun g() -> Void {
    let x = X(a=A[8_uz]())
    std::mem::ops::drop(x)
  }
)");

// A right shift of a signed comp argument is arithmetic, as at run time: "-8 >> 1" in an "S32" is -4.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_right_shift_of_a_negative_comp_argument_is_arithmetic, R"(
  cls A[cmp n: S32] { }
  fun h[cmp n: S32]() -> A[n >> 1_u32] { ret A[n >> 1_u32]() }
  fun g() -> Void {
    let x: A[-4_s32] = h[-8_s32]()
  }
)");

// Of an unsigned one it stays logical: "0x80000000 >> 1" in a "U32" is 0x40000000.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_right_shift_of_an_unsigned_comp_argument_is_logical, R"(
  cls A[cmp n: U32] { }
  fun h[cmp n: U32]() -> A[n >> 1_u32] { ret A[n >> 1_u32]() }
  fun g() -> Void {
    let x: A[1073741824_u32] = h[2147483648_u32]()
  }
)");

// "and" and "or" over comp parameters: kept as operations in the template, folded in each instance.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_logical_operators_over_comp_parameters, R"(
  cls C[cmp b: Bool] { }
  fun both[cmp x: Bool, cmp y: Bool]() -> C[x and y] { ret C[x and y]() }
  fun either[cmp x: Bool, cmp y: Bool]() -> C[x or y] { ret C[x or y]() }
  fun g() -> Void {
    let a: C[false] = both[true, false]()
    let b: C[true] = both[true, true]()
    let c: C[true] = either[false, true]()
    let d: C[false] = either[false, false]()
  }
)");

// ".not" on a comp bool is "== false": a literal folds where it is written, and a parameter, or an operation over
// parameters, in each instance.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_not_over_comp_bools, R"(
  cls C[cmp b: Bool] { }
  fun flip[cmp x: Bool]() -> C[x.not] { ret C[x.not]() }
  fun nand[cmp x: Bool, cmp y: Bool]() -> C[(x and y).not] { ret C[(x and y).not]() }
  fun g() -> Void {
    let a: C[false] = C[true.not]()
    let b: C[false] = flip[true]()
    let c: C[true] = flip[false]()
    let d: C[false] = nand[true, true]()
    let e: C[true] = nand[true, false]()
  }
)");

// A "cmp" constant as a comp argument is its value, keyed where it is declared, so "A[k]" is "A[5]": named directly,
// inside a comp expression, and declared from another constant (open bug 46; "check-comp-args.sh" names one through
// another module's namespace).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKey,
  test_valid_constant_as_a_comp_argument_is_its_value, R"(
  cmp k: S32 = 5
  cmp k2: S32 = k * 2
  cls A[cmp n: S32] { }
  fun g() -> Void {
    let a: A[5] = A[k]()
    let b: A[10] = A[k2]()
    let c: A[6] = A[k + 1]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKey,
  test_invalid_constant_as_a_comp_argument_of_another_value,
  SppTypeMismatchError, R"(
  cmp k: S32 = 5
  cls A[cmp n: S32] { }
  fun g() -> Void {
    let a: A[6] = A[k]()
  }
)");

// A call left open is keyed by what it is made of, not its text: one function
// named two ways is one, and so is one number (open bug 155).
#define OPEN_CALL_DECLS R"(
  cls Box[cmp n: U32] { }
  cmp fun far(a: U32) -> U32 { ret a + 1_u32 }
  cmp fun near(a: U32) -> U32 { ret a + 1_u32 }
  cmp fun add(a: U32, b: U32) -> U32 { ret a + b }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_function_named_two_ways, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[main::far(k)]) -> Void { }
  fun g[cmp k: U32](b: Box[far(k)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[5_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_number_written_two_ways, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[add(k, 0x10_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[add((k), 16_u32)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[20_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_char_and_string_written_two_ways, OPEN_CALL_DECLS R"(
  cmp fun tag(a: U32, c: Char, s: &StrView) -> U32 { ret a }
  fun f[cmp k: U32](b: Box[tag(k, 'A', "a\x41")]) -> Void { }
  fun g[cmp k: U32](b: Box[tag(k, '\x41', "aA")]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[4_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_another_char,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  cmp fun tag(a: U32, c: Char) -> U32 { ret a }
  fun f[cmp k: U32](b: Box[tag(k, 'A')]) -> Void { }
  fun g[cmp k: U32](b: Box[tag(k, 'B')]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[4_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_another_string,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  cmp fun tag(a: U32, s: &StrView) -> U32 { ret a }
  fun f[cmp k: U32](b: Box[tag(k, "\x41")]) -> Void { }
  fun g[cmp k: U32](b: Box[tag(k, "x41")]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[4_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_another_function,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[near(k)]) -> Void { }
  fun g[cmp k: U32](b: Box[far(k)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[5_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_another_number,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[add(k, 15_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[add(k, 16_u32)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[20_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_arguments_the_other_way_round,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32, cmp j: U32](b: Box[add(j, k)]) -> Void { }
  fun g[cmp k: U32, cmp j: U32](b: Box[add(k, j)]) -> Void { f[k, j](b) }
  fun h() -> Void { g[4_u32, 5_u32](Box[9_u32]()) }
)");

// An argument is its value, as it is outside a call (open bug 156).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_argument_folded, OPEN_CALL_DECLS R"(
  cmp three: U32 = 3_u32
  fun f[cmp k: U32](b: Box[add(k, 3_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[add(k, 1_u32 + 2_u32)]) -> Void { f[k](b) }
  fun i[cmp k: U32](b: Box[add(k, far(2_u32))]) -> Void { f[k](b) }
  fun j[cmp k: U32](b: Box[add(k, three)]) -> Void { f[k](b) }
  fun h() -> Void {
    g[4_u32](Box[7_u32]())
    i[4_u32](Box[7_u32]())
    j[4_u32](Box[7_u32]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_argument_folded_in_a_nested_call, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[add(far(add(k, 3_u32)), 1_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[add(far(add(k, 1_u32 + 2_u32)), 1_u32)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[9_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_object_argument_with_its_default_written, OPEN_CALL_DECLS R"(
  cls P {
    !public x: U32
    !public y: U32 = 2_u32
  }
  cmp fun px(p: P) -> U32 { ret p.x + p.y }
  fun f[cmp k: U32](b: Box[px(P(x=k))]) -> Void { }
  fun g[cmp k: U32](b: Box[px(P(y=2_u32, x=k))]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[6_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_argument_folded_to_another,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  fun f[cmp k: U32](b: Box[add(k, 4_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[add(k, 1_u32 + 2_u32)]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[7_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_object_argument_with_another_value,
  SppFunctionCallNoValidSignaturesError, OPEN_CALL_DECLS R"(
  cls P {
    !public x: U32
    !public y: U32 = 2_u32
  }
  cmp fun px(p: P) -> U32 { ret p.x + p.y }
  fun f[cmp k: U32](b: Box[px(P(x=k))]) -> Void { }
  fun g[cmp k: U32](b: Box[px(P(x=k, y=3_u32))]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[7_u32]()) }
)");

// What a branch holds is not evaluated to key it, as it may never run.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_branch_never_taken_is_not_evaluated, OPEN_CALL_DECLS R"(
  cmp fun div(a: U32, b: U32) -> U32 { ret a / b }
  fun f[cmp k: U32](b: Box[add(k, case k == 0_u32 { div(1_u32, 0_u32) } else { 1_u32 })]) -> Void { }
  fun g[cmp k: U32](b: Box[add(k, case k == 0_u32 { div(1_u32, 0_u32) } else { 1_u32 })]) -> Void { f[k](b) }
  fun h() -> Void { g[4_u32](Box[5_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_condition_not_reached_is_not_evaluated, OPEN_CALL_DECLS R"(
  cmp fun div(a: U32, b: U32) -> U32 { ret a / b }
  cmp fun pick(b: Bool) -> U32 { ret case b { 1_u32 } else { 2_u32 } }
  fun f[cmp k: U32](b: Box[pick(k != 0_u32 and div(4_u32, k) > 1_u32)]) -> Void { }
  fun g[cmp k: U32](b: Box[pick(0_u32 < k < div(4_u32, k))]) -> Void { }
  fun h() -> Void {
    f[0_u32](Box[2_u32]())
    g[0_u32](Box[2_u32]())
    f[2_u32](Box[1_u32]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_condition_using_what_is_binds, OPEN_CALL_DECLS R"(
  cmp fun pick(b: Bool) -> U32 { ret case b { 1_u32 } else { 2_u32 } }
  fun f[cmp k: Opt[U32]](b: Box[pick(k is Some(val) and val > 1_u32)]) -> Void { }
  fun g[cmp k: Opt[U32]](b: Box[pick(k is Some(val) and val > 1_u32)]) -> Void { f[k](b) }
  fun h() -> Void { g[Some(val=4_u32)](Box[1_u32]()) }
)");

// What an "and" or an "or" does not reach is not evaluated, outside a call
// either, as written and once a parameter is bound.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_bare_condition_not_reached, OPEN_CALL_DECLS R"(
  cls Flag[cmp b: Bool] { }
  cmp fun div(a: U32, b: U32) -> U32 { ret a / b }
  fun f[cmp k: U32](b: Flag[k != 0_u32 and div(4_u32, k) > 1_u32]) -> Void { }
  fun g[cmp k: U32](b: Flag[k == 0_u32 or div(4_u32, k) > 1_u32]) -> Void { }
  fun i[cmp k: U32](b: Flag[0_u32 < k < div(4_u32, k)]) -> Void { }
  fun h() -> Void {
    f[0_u32](Flag[false]())
    f[2_u32](Flag[true]())
    f[4_u32](Flag[false]())
    g[0_u32](Flag[true]())
    g[4_u32](Flag[false]())
    i[0_u32](Flag[false]())
    i[1_u32](Flag[true]())
    let a: Flag[false] = Flag[1_u32 > 2_u32 and div(1_u32, 0_u32) > 1_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_bare_condition_reached,
  SppDivisionByZeroError, OPEN_CALL_DECLS R"(
  cls Flag[cmp b: Bool] { }
  cmp fun div(a: U32, b: U32) -> U32 { ret a / b }
  fun h() -> Void {
    let a: Flag[false] = Flag[2_u32 > 1_u32 and div(1_u32, 0_u32) > 1_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_bare_condition_decided_is_its_other_side, OPEN_CALL_DECLS R"(
  cls Flag[cmp b: Bool] { }
  fun f[cmp a: Bool, cmp b: Bool](x: Flag[a and b]) -> Void { }
  fun g[cmp b: Bool](x: Flag[b]) -> Void { f[true, b](x) }
  fun h() -> Void { g[false](Flag[false]()) }
)");

// The right of an "and" can use what an "is" on its left binds: one value.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_bare_condition_using_what_is_binds, OPEN_CALL_DECLS R"(
  cls Flag[cmp b: Bool] { }
  fun f[cmp k: Opt[U32]](b: Flag[k is Some(val) and val > 1_u32]) -> Void { }
  fun g[cmp k: Opt[U32]](b: Flag[k is Some(val) and val > 1_u32]) -> Void { f[k](b) }
  fun h() -> Void {
    g[Some(val=4_u32)](Flag[true]())
    g[Some(val=1_u32)](Flag[false]())
  }
)");

// A "None" read in place of "k" is still an "Opt[U32]", so "Some" has a "T" to infer.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_bare_condition_using_what_is_binds_of_none, OPEN_CALL_DECLS R"(
  cmp nothing: Opt[U32] = None
  cls Flag[cmp b: Bool] { }
  fun f[cmp k: Opt[U32]](b: Flag[k is Some(val) and val > 1_u32]) -> Void { }
  fun g() -> Void { f[nothing](Flag[false]()) }
)");

// A value read in place of a name has the type the name has, which the value does not say where that is a variant: what
// is asked of it, and which overload takes it, is the same as for the name ("comp_generics::HeldAs", open bug 162).
#define HELD_DECLS R"(
  cls Flag[cmp b: Bool] { }
  cls Num[cmp n: U32] { }
  cmp no_num: Opt[U32] = None
  cmp no_bool: Opt[Bool] = None
  cmp fun none_num() -> Opt[U32] { ret None }
  cmp fun none_bool() -> Opt[Bool] { ret None }
  cmp fun pick(o: Opt[U32], j: U32) -> U32 { ret 1_u32 + j }
  cmp fun pick(o: Opt[Bool], j: U32) -> U32 { ret 2_u32 + j }
  cmp fun pick(o: None, j: U32) -> U32 { ret 3_u32 + j }
  cmp fun is_wide(v: U32 or Bool) -> Bool { ret true }
  cmp fun is_wide(v: U32) -> Bool { ret false }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_other_variant, HELD_DECLS R"(
  cmp failed: Res[U32, Bool] = Fail(err=true)
  fun f[cmp k: Res[U32, Bool]](b: Flag[k is Pass(val) and val > 1_u32]) -> Void { }
  fun g() -> Void { f[failed](Flag[false]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_nested_variant, HELD_DECLS R"(
  cmp inner: Opt[Opt[U32]] = Some(val=None)
  fun f[cmp k: Opt[Opt[U32]]](b: Flag[k is Some(val=Some(val)) and val > 1_u32]) -> Void { }
  fun g() -> Void { f[inner](Flag[false]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_variant_of_a_generic, HELD_DECLS R"(
  fun f[T: Copy, cmp k: Opt[T]](a: T, b: Flag[k is Some(val)]) -> Void { }
  fun g() -> Void { f[U32, no_num](1_u32, Flag[false]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_variant_in_a_tuple, HELD_DECLS R"(
  cmp both: (Opt[U32], U32) = (None, 1_u32)
  fun f[cmp k: (Opt[U32], U32)](b: Flag[k.0 is Some(val) and val > 1_u32], c: Num[pick(k.0, k.1)]) -> Void { }
  fun g() -> Void { f[both](Flag[false](), Num[2_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_variant_in_an_array, HELD_DECLS R"(
  cmp all: Arr[Opt[U32], 2_uz] = [None, Some(val=5_u32)]
  fun f[cmp k: Arr[Opt[U32], 2_uz]](b: Flag[k.1 is Some(val) and val > 1_u32], c: Flag[k.0 is Some(val)]) -> Void { }
  fun g() -> Void { f[all](Flag[true](), Flag[false]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_parameter_of_a_class, HELD_DECLS R"(
  cls Box[cmp k: Opt[U32]] { !public b: Flag[k is Some(val) and val > 1_u32] }
  fun g() -> Void { let x = Box[no_num](b=Flag[false]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_default_argument, HELD_DECLS R"(
  fun f[cmp k: Opt[U32]](a: U32, b: Bool = k is Some(val) and val > 1_u32) -> Bool { ret b }
  fun g() -> Bool { ret f[no_num](1_u32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_overload_taking_the_variant, HELD_DECLS R"(
  cmp three: U32 or Bool = 3_u32
  fun f[cmp k: Opt[U32]](b: Num[pick(k, 0_u32)]) -> Void { }
  fun h[cmp k: U32 or Bool](b: Flag[is_wide(k)]) -> Void { }
  fun g() -> Void {
    f[no_num](Num[1_u32]())
    h[three](Flag[true]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_overload_by_what_a_constant_is, HELD_DECLS R"(
  fun g(a: Num[pick(no_num, 0_u32)], b: Num[pick(no_bool, 0_u32)]) -> Void { }
  fun h() -> Void { g(Num[1_u32](), Num[2_u32]()) }
)");

// One value of two types is two keys: what is still open was keyed by the value, so the second was the first.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_same_value_of_two_types_in_an_open_call, HELD_DECLS R"(
  fun f[cmp j: U32](a: Num[pick(no_num, j)], b: Num[pick(no_bool, j)]) -> Void { }
  fun g() -> Void { f[0_u32](Num[1_u32](), Num[2_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_same_value_from_two_calls_in_an_open_call, HELD_DECLS R"(
  fun f[cmp j: U32](a: Num[pick(none_num(), j)], b: Num[pick(none_bool(), j)]) -> Void { }
  fun g() -> Void { f[0_u32](Num[1_u32](), Num[2_u32]()) }
)");

// A constant, a parameter bound to it and a call giving it are one value of one type, so one key.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_same_value_of_one_type_in_an_open_call, HELD_DECLS R"(
  fun f[cmp k: Opt[U32], cmp j: U32](a: Num[pick(k, j)]) -> Void { }
  fun g[cmp j: U32](a: Num[pick(no_num, j)], b: Num[pick(none_num(), j)]) -> Void {
    f[no_num, j](a)
    f[no_num, j](b)
  }
  fun h() -> Void { g[0_u32](Num[1_u32](), Num[1_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_same_value_passed_on_while_open, HELD_DECLS R"(
  fun f[cmp k: Opt[U32], cmp l: Opt[Bool], cmp j: U32](a: Num[pick(k, j)], b: Num[pick(l, j)]) -> Void { }
  fun g[cmp i: U32]() -> Void { f[no_num, no_bool, i](Num[pick(no_num, i)](), Num[pick(no_bool, i)]()) }
  fun h() -> Void { g[0_u32]() }
)");

// "None" is the object it makes before it is evaluated too: a default given it kept the name "k" (internal error).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_default_argument_passing_none_on, HELD_DECLS R"(
  cmp fun size(o: Opt[U32]) -> U32 { ret 3_u32 }
  fun f[cmp k: Opt[U32]](a: U32, b: U32 = size(k)) -> U32 { ret b }
  fun g() -> U32 { ret f[no_num](1_u32) }
)");

// A literal is of one member of a variant, as an object is: any was taken for the member asked for.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyHeldValue,
  test_valid_literal_of_another_member, HELD_DECLS R"(
  cmp three: U32 or Bool = 3_u32
  cmp truth: U32 or Bool = true
  fun f[cmp k: U32 or Bool](b: Flag[k is U32()]) -> Void { }
  fun g(a: Flag[three is U32()], b: Flag[truth is U32()]) -> Void { }
  fun h() -> Void {
    g(Flag[true](), Flag[false]())
    f[three](Flag[true]())
    f[truth](Flag[false]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyHeldValue,
  test_invalid_parameter_passed_on_as_a_wider_one,
  SppFunctionCallNoValidSignaturesError, HELD_DECLS R"(
  fun f[cmp k: U32 or Bool](b: Flag[is_wide(k)]) -> Void { }
  fun g[cmp n: U32](b: Flag[is_wide(n)]) -> Void { f[n](b) }
  fun h() -> Void { g[3_u32](Flag[false]()) }
)");

#undef HELD_DECLS

// "**" is no comp operation, over a parameter as over values (it was an internal error there).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_power_of_a_parameter, SppCompTimeConstantError, R"(
  cls W[cmp n: U32] { }
  fun f[cmp n: U32]() -> Void { let w = W[n ** 2_u32]() }
  fun g() -> Void { f[3_u32]() }
)");

// An operator of a class's own is a call: its value is what that gives.
#define OPEN_OPERATOR_DECLS R"(
  use std::ops::add::Add
  cls P { !public x: U32 }
  sup P ext std::copy::Copy { }
  sup P ext Add { cmp fun add(self, that: P) -> P { ret P(x=self.x + that.x) } }
  cls W[cmp p: P] { }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompKeyOpenCall,
  test_valid_operator_on_objects, OPEN_OPERATOR_DECLS R"(
  fun f[cmp p: P](w: W[p + P(x=2_u32)]) -> Void { }
  fun g(w: W[P(x=1_u32) + P(x=2_u32)]) -> Void { }
  fun h() -> Void {
    f[P(x=1_u32)](W[P(x=3_u32)]())
    g(W[P(x=3_u32)]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompKeyOpenCall,
  test_invalid_operator_on_objects_another_value, SppFunctionCallNoValidSignaturesError, OPEN_OPERATOR_DECLS R"(
  fun f[cmp p: P](w: W[p + P(x=2_u32)]) -> Void { }
  fun h() -> Void { f[P(x=1_u32)](W[P(x=4_u32)]()) }
)");
#undef OPEN_OPERATOR_DECLS

#undef OPEN_CALL_DECLS
