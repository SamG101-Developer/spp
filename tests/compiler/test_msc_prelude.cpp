#include "test_macros.hpp"

import spp.asts.ast;
import spp.asts.module_implementation_ast;
import spp.asts.module_prototype_ast;
import spp.asts.use_statement_ast;
import spp.asts.use_statement_variable_ast;
import spp.compiler.compiler_boot;
import spp.compiler.module_tree;
import spp.compiler.prelude;
import spp.lex.lexer;
import spp.parse.parser_spp;
import spp.utils.error_formatter;
import spp.utils.progress;

// The prelude is parsed once, as a file of its own beside the modules: every line of it is a "use" at a position its
// own formatter owns, and quotes as the prelude's.
TEST(TestPrelude, test_the_prelude_is_a_file_of_its_own) {
  using spp::utils::errors::ErrorFormatter;
  const auto root = std::filesystem::temp_directory_path() / ("spp prelude " + std::to_string(std::random_device()()));
  std::filesystem::create_directories(root / "src");
  auto tree = spp::compiler::ModuleTree(root);
  std::filesystem::remove_all(root);

  auto bar = spp::utils::ProgressBar("", 1, false);
  auto boot = spp::compiler::CompilerBoot();
  boot.Lex(bar, tree);
  boot.Parse(bar, tree);
  EXPECT_TRUE(tree.ViewModules().empty());

  // Each "use" but those "!cfg" leaves out.
  auto const &prelude = tree.Prelude();
  auto const &members = prelude.ModuleAst->Impl->Members;
  auto lines = 0uz;
  auto conditional = 0uz;
  for (auto at = spp::compiler::kPrelude.find("use "); at != spp::Str::npos;
       at = spp::compiler::kPrelude.find("use ", at + 1)) { ++lines; }
  for (auto at = spp::compiler::kPrelude.find("!cfg"); at != spp::Str::npos;
       at = spp::compiler::kPrelude.find("!cfg", at + 1)) { ++conditional; }
  EXPECT_LE(members.size(), lines);
  EXPECT_GE(members.size(), lines - conditional);

  for (auto const &member : members) {
    // A "use" of a type, or of a function or annotation.
    ASSERT_TRUE(member->To<spp::asts::UseStatementAst>() != nullptr
      or member->To<spp::asts::UseStatementVariableAst>() != nullptr) << member->ToString();
    EXPECT_EQ(ErrorFormatter::Owning(*member), prelude.Formatter.get());
  }
  EXPECT_TRUE(prelude.Formatter->IsPrelude());
  const auto quoted = spp_test::StripAnsi(prelude.Formatter->ErrorAst(*members.front(), "", "here"));
  EXPECT_NE(quoted.find("in the prelude every file imports"), spp::Str::npos) << quoted;
  EXPECT_NE(quoted.find("use std::annotations::annotation"), spp::Str::npos) << quoted;

  // A module gets a copy of every line but its own namespace's: not one nested below it, or one it only starts like.
  const auto count_for = [&](spp::Vec<spp::Str> const &ns_parts) {
    return spp::compiler::PreludeFor(*prelude.ModuleAst, ns_parts).size();
  };
  EXPECT_EQ(count_for({"main"}), members.size());
  EXPECT_EQ(count_for({"std", "vector"}), members.size() - 1);
  EXPECT_EQ(count_for({"std", "mem", "ops"}), members.size() - 1);
  EXPECT_EQ(count_for({"std", "mem"}), members.size());
  EXPECT_EQ(count_for({"std", "str"}), members.size());

  // Each copy is a node of its own, at the line it was copied from.
  const auto first = spp::compiler::PreludeFor(*prelude.ModuleAst, {"main"});
  const auto second = spp::compiler::PreludeFor(*prelude.ModuleAst, {"main"});
  EXPECT_NE(first.front()->GetNodeId(), members.front()->GetNodeId());
  EXPECT_NE(first.front()->GetNodeId(), second.front()->GetNodeId());
  EXPECT_EQ(first.front()->PosStart(), members.front()->PosStart());
}

// The prelude's lines are of another file, so they do not move where a module starts and ends.
TEST(TestPrelude, test_the_prelude_is_no_part_of_a_modules_span) {
  const auto span_of = [](spp::Str const &code) {
    auto tokens = spp::lex::Lexer(code).Lex();
    const auto file = spp::Shared<spp::utils::errors::ErrorFormatter>(
      spp::utils::errors::ErrorFormatter::ForFile(code, "main.spp"));
    const auto line_code = spp::Str("use std::vector::Vec");
    const auto line = spp::lex::Lexer(line_code).Lex();
    const auto prelude_file = spp::Shared<spp::utils::errors::ErrorFormatter>(
      spp::utils::errors::ErrorFormatter::ForPrelude(line_code, "<prelude>"));
    const auto prelude = spp::parse::ParserSpp(line, prelude_file).Parse();
    const auto mod = spp::parse::ParserSpp(std::move(tokens), file).Parse();
    const auto before = spp::Pair(mod->PosStart(), mod->PosEnd());
    mod->Impl->AppendPrelude(spp::compiler::PreludeFor(*prelude, {"main"}));
    EXPECT_EQ(mod->PosStart(), before.first);
    EXPECT_EQ(mod->PosEnd(), before.second);
    return before;
  };
  EXPECT_NE(span_of("fun f() -> Void { }\n").first, 0uz);
  EXPECT_EQ(span_of("# nothing here\n"), spp::Pair(0uz, 0uz));
}

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_zero_type_annotation_without_an_import, R"(
  !zero_type
  cls Marker { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_abstract_method_annotation_without_an_import, R"(
  cls A { }

  sup A {
    !abstract_method
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_virtual_method_annotation_without_an_import, R"(
  cls A { }

  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_ffi_annotation_without_an_import, R"(
  !ffi(symbol="zz_absent")
  fun g(a: S32) -> S32 { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_visibility_annotations_without_an_import, R"(
  !public
  cls A { }

  !private
  cls B { }

  !protected
  cls C { }

  !package
  cls D { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_test_annotation_without_an_import, R"(
  !test
  fun a_unit_test() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_prelude_types_without_an_import, R"(
  fun f(a: Vec[S32], b: Opt[Str], c: Bool) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_annotation_zero_type,
  SppIdentifierDuplicateError, R"(
  use std::annotations::zero_type

  !zero_type
  cls Marker { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_annotation_abstract_method,
  SppIdentifierDuplicateError, R"(
  use std::annotations::abstract_method
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  use std::vector::Vec
)");

// A type declared over a prelude name is not a shadowing, as a comptime variable's would be: it is a redefinition,
// reported on the declaration alone (the prelude's is not written by the author).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_class_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  cls Vec { }
)");

// An alias declared over a prelude name is the same redefinition. Its target
// being a generic instance used to ICE first ("an instance keyed before the
// precompiled templates are recorded"): the prelude's own "Vec" alias checked
// its new name for a borrow by resolving it, which found the author's alias and
// keyed its target as names were declared.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_alias_of_an_instance_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  cls Box[T] { }

  type Vec = Box[S32]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_alias_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  type Vec = Str
)");
