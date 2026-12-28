#include "test_macros.hpp"

import spp.parse.errors.parser_error;

namespace {
  /// Compile "code", expect a type mismatch, and answer its
  /// message as plain text (empty, and a failure, if none).
  auto TypeMismatchText(spp::Str code) -> spp::Str {
    try {
      build_temp_project(std::move(code));
    }
    catch (spp::analyse::errors::SppTypeMismatchError const &e) {
      return spp_test::StripAnsi(e.what());
    }
    ADD_FAILURE() << "Expected a type mismatch error.";
    return {};
  }
}

// A type written in source is shown as written, with the qualified form it resolved to beside it.

TEST(TestErrorMessages, test_written_type_shown_with_its_qualified_form) {
  const auto text = TypeMismatchText(R"(
  fun f() -> Void {
    let x: S32 = false
  }
)");
  EXPECT_NE(text.find("Expected type S32 (aka std::num::sized_integer::SizedInteger[w=32_u32, signed=true])"),
    std::string::npos) << text;
}

TEST(TestErrorMessages, test_alias_shown_by_its_own_name) {
  const auto text = TypeMismatchText(R"(
  type Num = S32
  fun f() -> Void {
    let x: Num = false
  }
)");
  EXPECT_NE(text.find("Expected type Num (aka std::num::sized_integer::SizedInteger[w=32_u32, signed=true])"),
    std::string::npos) << text;
}

// Nothing to add when the written text already is the qualified form, or when nothing was written.

TEST(TestErrorMessages, test_fully_qualified_type_has_no_aka) {
  const auto text = TypeMismatchText(R"(
  fun f() -> Void {
    let x: std::boolean::Bool = 1
  }
)");
  EXPECT_NE(text.find("Expected type std::boolean::Bool"), std::string::npos) << text;
  EXPECT_EQ(text.find("(aka"), std::string::npos) << text;
}

// "Self" is shown as written, with the class it stands for beside it.

TEST(TestErrorMessages, test_self_shown_with_its_class) {
  const auto text = TypeMismatchText(R"(
  cls A { }
  sup A {
    !public fun m(&self) -> Void {
      let x: Self = false
    }
  }
)");
  EXPECT_NE(text.find("Expected type Self (aka "), std::string::npos) << text;
}

TEST(TestErrorMessages, test_self_generic_argument_shown_as_written) {
  const auto text = TypeMismatchText(R"(
  cls Box[T] { !public v: T }
  sup [T] Box[T] {
    !public fun m(&self) -> Void {
      let x: Vec[Self] = false
    }
  }
  fun f() -> Void {
    let b = Box(v=1)
    b.m()
  }
)");
  EXPECT_NE(text.find("Expected type Vec[Self] (aka "), std::string::npos) << text;
}

// Re-importing a name the prelude already brings in shows only the author's "use", never the prelude's.

TEST(TestErrorMessages, test_reimporting_a_prelude_name_points_at_the_authors_import) {
  auto text = spp::Str();
  try {
    build_temp_project(R"(
  use std::annotations::abstract_method
  fun f() -> Void { }
)");
  }
  catch (spp::analyse::errors::SppIdentifierDuplicateError const &e) {
    text = spp_test::StripAnsi(e.what());
  }
  ASSERT_FALSE(text.empty()) << "Expected an identifier duplicate error.";
  EXPECT_NE(text.find("The prelude already imports"), std::string::npos) << text;
  EXPECT_EQ(text.find("<end of file>"), std::string::npos) << text;
  EXPECT_EQ(text.find("First "), std::string::npos) << text;
}

// A file that ends early (an unclosed "{") runs the parser on into the prelude appended behind it: the syntax error is
// at the end of the file, not in the prelude (which would blame a compiler and std that do not match).

TEST(TestErrorMessages, test_an_unclosed_brace_is_reported_at_the_end_of_the_file) {
  auto text = spp::Str();
  try {
    build_temp_project(R"(
  fun f() -> Void {
    let x = 1
)");
  }
  catch (spp::parse::errors::SppSyntaxError const &e) {
    text = spp_test::StripAnsi(e.what());
  }
  ASSERT_FALSE(text.empty()) << "Expected a syntax error.";
  EXPECT_NE(text.find("at the end of the file"), std::string::npos) << text;
  EXPECT_NE(text.find("got the end of the file"), std::string::npos) << text;
  EXPECT_EQ(text.find("in the prelude"), std::string::npos) << text;
  EXPECT_EQ(text.find("use std::"), std::string::npos) << text;
}

// An error's context blocks come before its own block, and the note and help close it.

TEST(TestErrorMessages, test_move_from_borrowed_memory_shows_the_borrow_before_the_note) {
  auto text = spp::Str();
  try {
    build_temp_project(R"(
  cls T { }
  cls A { !public v: T }
  fun f(a: &A) -> Void {
    let t = a.v
  }
)");
  }
  catch (spp::analyse::errors::SppMoveFromBorrowedMemoryError const &e) {
    text = spp_test::StripAnsi(e.what());
  }
  ASSERT_FALSE(text.empty()) << "Expected a move from borrowed memory error.";
  const auto borrowed = text.find("Memory was borrowed here");
  const auto note = text.find("= Note:");
  ASSERT_NE(borrowed, std::string::npos) << text;
  ASSERT_NE(note, std::string::npos) << text;
  EXPECT_LT(borrowed, note) << text;
}

// A type inferred off part of an argument ("T" off a "Vec[T]") is shown as itself, pointed at that argument; it was
// shown as the argument's type with itself as the "aka".
// FIXED

TEST(TestErrorMessages, test_type_inferred_off_part_of_an_argument_shown_as_itself) {
  auto text = spp::Str();
  try {
    build_temp_project(R"(
  cls NotCopy { }
  fun h[T: std::copy::Copy](a: Vec[T]) -> Void { }
  fun g() -> Void { h(Vec[NotCopy]::new()) }
)");
  }
  catch (spp::analyse::errors::SppFunctionCallNoValidSignaturesError const &e) {
    for (auto const &m : e.Blocks()) { text += spp_test::StripAnsi(spp::Str(m)); }
  }
  ASSERT_FALSE(text.empty()) << "Expected a no valid signatures error.";
  EXPECT_NE(text.find("Concrete type provided here as main::NotCopy"), std::string::npos) << text;
  EXPECT_EQ(text.find("(aka main::NotCopy)"), std::string::npos) << text;
}

// An unknown name's suggestion is drawn from what that position can reach, and only offered when it shares at least
// half its characters ("ClosestMatch").

namespace {
  /// Compile "code", expect an unknown identifier, and answer its
  /// message as plain text (empty, and a failure, if none).
  auto UnknownIdentifierText(spp::Str code) -> spp::Str {
    try {
      build_temp_project(std::move(code));
    }
    catch (spp::analyse::errors::SppIdentifierUnknownError const &e) {
      return spp_test::StripAnsi(e.what());
    }
    ADD_FAILURE() << "Expected an unknown identifier error.";
    return {};
  }
}

TEST(TestErrorMessages, test_unknown_namespace_function_suggests_its_own) {
  const auto text = UnknownIdentifierText(R"(
  fun f() -> Void { std::console::printn("x") }
)");
  EXPECT_NE(text.find("did you mean 'println'?"), std::string::npos) << text;
}

TEST(TestErrorMessages, test_unknown_use_target_suggests_the_namespaces_own) {
  const auto text = UnknownIdentifierText(R"(
  use std::console::printn
)");
  EXPECT_NE(text.find("did you mean 'println'?"), std::string::npos) << text;
}

// A "cmp" constant is reached with "::", so it is no suggestion for a "." access, however close.
TEST(TestErrorMessages, test_unknown_attribute_suggests_only_what_dot_reaches) {
  const auto text = UnknownIdentifierText(R"(
  cls A { !public value: S32 }
  sup A { !public cmp valuz: S32 = 1 }
  fun f(a: A) -> Void { let x = a.valuzz }
)");
  EXPECT_NE(text.find("did you mean 'value'?"), std::string::npos) << text;
  EXPECT_EQ(text.find("'valuz'"), std::string::npos) << text;
}

TEST(TestErrorMessages, test_unknown_identifier_with_nothing_close_suggests_nothing) {
  const auto text = UnknownIdentifierText(R"(
  fun f() -> Void {
    let count = 1
    let y = cxyz
  }
)");
  EXPECT_EQ(text.find("did you mean"), std::string::npos) << text;
}

// A member reached through forwarding is a suggestion too: "Wrapper" forwards to "Inner", which has "value".
TEST(TestErrorMessages, test_unknown_attribute_suggests_through_forwarding) {
  const auto text = UnknownIdentifierText(R"(
  use std::ops::fwd::FwdRef
  cls Inner { !public value: S32 }
  cls Wrapper { !public inner: Inner }
  sup Wrapper ext FwdRef[Inner] {
    cor fwd_ref(&self) -> GenOnce[&Inner] { gen &self.inner }
  }
  fun f(w: &Wrapper) -> Void { let x = w.valu }  # spellchecker:disable-line
)");
  EXPECT_NE(text.find("did you mean 'value'?"), std::string::npos) << text;
}

// A variant and a "dyn" type are shown as they are written ("A or B", "dyn W"), not as the classes they stand for.

TEST(TestErrorMessages, test_variant_shown_as_its_members_joined_by_or) {
  const auto text = TypeMismatchText(R"(
  fun f(a: S32 or Bool) -> Void {
    let x: S32 = a
  }
)");
  EXPECT_NE(text.find("Found type S32 or Bool"), std::string::npos) << text;
  EXPECT_EQ(text.find("std::variant::Var["), std::string::npos) << text;
}

TEST(TestErrorMessages, test_borrowed_variant_shown_bracketed) {
  const auto text = TypeMismatchText(R"(
  fun f(a: &std::variant::Var[S32, Bool]) -> Void {
    let x: S32 = a
  }
)");
  EXPECT_NE(text.find("&(S32 or Bool)"), std::string::npos) << text;
}

TEST(TestErrorMessages, test_variant_inside_a_generic_argument_shown_as_written) {
  const auto text = TypeMismatchText(R"(
  fun f(a: Opt[S32 or Bool]) -> Void {
    let x: S32 = a
  }
)");
  EXPECT_NE(text.find("Opt[T=S32 or Bool]"), std::string::npos) << text;
}

TEST(TestErrorMessages, test_dyn_type_shown_as_written) {
  const auto text = TypeMismatchText(R"(
  cls Widget { }
  sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
  }
  fun f(w: &dyn Widget) -> Void {
    let x: S32 = w
  }
)");
  EXPECT_NE(text.find("Found type &dyn Widget"), std::string::npos) << text;
  EXPECT_EQ(text.find("std::dynamic::Dyn["), std::string::npos) << text;
}

// A constant that depends on itself is raised where it is read again, with each read on the way there.

TEST(TestErrorMessages, test_circular_constants_shown_with_each_read) {
  auto text = spp::Str();
  try {
    build_temp_project(R"(
  cmp a: S32 = b + 1
  cmp b: S32 = c + 2
  cmp c: S32 = a + 3
)");
  }
  catch (spp::analyse::errors::SppCompTimeConstantError const &e) { text = spp_test::StripAnsi(e.what()); }

  const auto first = text.find("This is needed first");
  EXPECT_NE(first, std::string::npos) << text;
  EXPECT_NE(text.find("This is needed first", first + 1), std::string::npos) << text;
  EXPECT_NE(text.find("This needs its own value to be worked out"), std::string::npos) << text;
}
