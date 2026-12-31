#include "test_macros.hpp"

import spp.asts._all;
import spp.asts.utils.ast_utils;
import spp.parse.parser_spp;

// "AstCloneShared" gives a clone whose "enable_shared_from_this" base is set, whether the ast allocates its shared
// clone itself ("CloneShared", the type asts) or is cloned and wrapped as the type asked for (an identifier). A clone
// wrapped as a "Shared<Ast>" leaves a base below "Ast" unset, and "shared_from_this" on it throws "bad_weak_ptr".

TEST(TestAstClone, test_shared_clone_of_an_identifier_shares_from_this) {
  const auto ident = spp::MakeShared<spp::asts::IdentifierAst>(0uz, "x");
  const auto clone = spp::asts::AstCloneShared(ident);
  ASSERT_NE(clone, nullptr);
  EXPECT_NE(clone.get(), ident.get());
  EXPECT_EQ(clone->Val, "x");
  EXPECT_EQ(clone->shared_from_this().get(), clone.get());
}

TEST(TestAstClone, test_shared_clone_of_a_type_shares_from_this) {
  const spp::Shared<spp::asts::TypeAst> type = spp::asts::TypeIdentifierAst::FromString("Foo");
  const auto clone = spp::asts::AstCloneShared(type);
  ASSERT_NE(clone, nullptr);
  EXPECT_NE(clone.get(), type.get());
  EXPECT_EQ(clone->ToString(), "Foo");
  EXPECT_EQ(clone->shared_from_this().get(), clone.get());
}

TEST(TestAstClone, test_clone_of_a_string_literal_keeps_a_nul) {
  using namespace std::string_literals;
  const auto literal = spp::asts::StringLiteralAst(true, {0uz, "\"a\0b\""s});
  EXPECT_EQ(literal.Clone()->ToString(), "b\"a\0b\""s);
}

// The tokens are values in the asts, so a clone has them where they were written.
namespace {
  auto ExpectSameClone(spp::Str const &code, auto method) -> void {
    auto parser = spp::parse::ParserSpp(code);
    const auto ast = (parser.*method)();
    ASSERT_NE(ast, nullptr) << code;
    const auto clone = ast->Clone();
    EXPECT_EQ(clone->ToString(), ast->ToString());
    EXPECT_EQ(clone->PosStart(), ast->PosStart()) << code;
    EXPECT_EQ(clone->PosEnd(), ast->PosEnd()) << code;
  }
}

TEST(TestAstClone, test_the_tokens_of_parameters_and_arguments) {
  using spp::parse::ParserSpp;
  ExpectSameClone("  [T: A and B, U=S32, cmp n: USize and n > 0_uz = 1_uz, ..Ts]",
    &ParserSpp::ParseGenericParameterGroup);
  ExpectSameClone("  [cmp ..ns: USize]", &ParserSpp::ParseGenericParameterGroup);
  ExpectSameClone("  (&mut self, a: S32, b: S32 = 5, ..c: S32)", &ParserSpp::ParseFunctionParameterGroup);
  ExpectSameClone("  (1, &a, ..b, c=2, d=&mut e)", &ParserSpp::ParseFunctionCallArgumentGroup);
  ExpectSameClone("  (a=1, b, ..c)", &ParserSpp::ParseObjectInitializerArgumentGroup);
}

TEST(TestAstClone, test_the_tokens_of_statements) {
  using spp::parse::ParserSpp;
  for (auto const *code : {
         "  let mut x: S32 = 1", "  let x = 1", "  let x: S32", "  a.b, c = 1, 2", "  ret", "  ret 1", "  exit",
         "  exit exit", "  exit exit 5", "  exit skip", "  skip", "  type A[T] = B[T]", "  { a }",
         "  loop a { b } else { c }"}) {
    ExpectSameClone(code, &ParserSpp::ParseStatement);
  }
  ExpectSameClone("  cmp a: S32 = 1", &ParserSpp::ParseCmpStatement);
  ExpectSameClone("  use a::B", &ParserSpp::ParseUseStatement);
  ExpectSameClone("  !public", &ParserSpp::ParseAnnotation);
}

TEST(TestAstClone, test_the_tokens_of_patterns) {
  using spp::parse::ParserSpp;
  for (auto const *code : {
         "  let (mut a, _, ..b) = x", "  let [a, ..] = x", "  let P(a, b=(c, _), ..) = x", "  let P(a as b) = x",
         "  a is P(b=1, ..)", "  case x of { is P(a, b=[1, _, ..mut c]) and a > b { 1 }\n else { 2 } }",
         "  case x of { is (&a, &mut b) { 1 }\n == 1, 2 { 2 }\n else case y { 3 } }"}) {
    ExpectSameClone(code, &ParserSpp::ParseStatement);
  }
}

TEST(TestAstClone, test_the_tokens_of_expressions) {
  using spp::parse::ParserSpp;
  for (auto const *code : {
         "  a + b * c", "  a < b < c", "  a and b or c", "  .. + a", "  a += 1", "  ~a", "  (a)", "  (1, ..a)", "  ()",
         "  [1, 2]", "  [1; n]", "  a.b.0", "  a::b", "  a[1]", "  a[mut 1]", "  a[mut 1 to 2]", "  a[to]", "  a@", "  a?",
         "  a.res", "  a.res(1)", "  a.await", "  a.not", "  async f()", "  true", "  gen", "  gen &mut a",
         "  gen with a", "  loop a in b { c }", "  || 1", "  |a: S32 caps &b| -> S32 { ret a }",
         "  12", "  -0x1f_u8", "  1.5", "  -1.25_f64", "  'a'", "  b'a'", "  \"a\"", "  b\"a\\n\""}) {
    ExpectSameClone(code, &ParserSpp::ParseExpression);
  }
}
