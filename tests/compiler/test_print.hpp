#pragma once

// Whether an ast prints as the source it was parsed from ("Ast::ToString"): what it prints parses back, prints the same
// again, and has the tokens the source has. The last is what finds a part left out that need not be there: "let x"
// for "let mut x" parses, and prints the same twice.

#include "test_macros.hpp"

import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.utils.expr_parts;
import spp.asts._all;
import spp.lex.lexer;
import spp.lex.tokens;
import spp.parse.parser_spp;
import spp.parse.errors.parser_error;
import spp.utils.error_formatter;

namespace spp_test {
  /// The tokens of "code", as text, less what is not kept or is added on purpose: a comma before a closing bracket, and
  /// brackets that only group, as an operator prints in its own ("(a + b)"), and the "of { }" of a "case" and the "{ }"
  /// of an "else { case .. }", as "case x is P { }" and "else case" are parsed to those.
  inline auto TokensOf(spp::Str const &code) -> spp::Vec<spp::Str> {
    using enum spp::lex::SppTokenType;
    struct Open {
      std::size_t At;
      bool Groups;
    };
    auto out = spp::Vec<spp::Str>();
    auto open = spp::Vec<Open>();
    auto last = SP_NO_TOK;
    const auto tokens = spp::lex::Lexer(code).Lex();
    for (auto i = 0uz; i < tokens.size(); ++i) {
      auto const &token = tokens[i];
      auto text = code.substr(token.Offset, token.Length);
      if (token.Type == TK_RIGHT_PARENTHESIS or token.Type == TK_RIGHT_SQUARE_BRACKET) {
        if (not out.empty() and out.back() == ",") { out.pop_back(); }
      }
      if (token.Type == TK_LEFT_PARENTHESIS or token.Type == TK_LEFT_SQUARE_BRACKET
        or token.Type == TK_LEFT_CURLY_BRACE) {
        // One after a name or a closing bracket is a call's or a pattern's.
        const auto applies = not token.AfterNewline and (last == LX_IDENTIFIER or last == LX_TYPE_IDENTIFIER
          or last == TK_RIGHT_SQUARE_BRACKET or last == TK_RIGHT_PARENTHESIS or last == KW_RES);
        const auto is_of = token.Type == TK_LEFT_CURLY_BRACE and last == KW_OF;
        if (is_of) { out.pop_back(); }
        const auto is_else_case = token.Type == TK_LEFT_CURLY_BRACE and last == KW_ELSE
          and i + 1 < tokens.size() and tokens[i + 1].Type == KW_CASE;
        open.emplace_back(out.size(), is_of or is_else_case or (token.Type == TK_LEFT_PARENTHESIS and not applies));
      }
      else if (token.Type == TK_COMMA and not open.empty() and out[open.back().At] == "(") {
        open.back().Groups = false;
      }
      last = token.Type;
      if (text.empty()) { continue; }
      out.emplace_back(std::move(text));
      const auto closes = token.Type == TK_RIGHT_PARENTHESIS or token.Type == TK_RIGHT_SQUARE_BRACKET
        or token.Type == TK_RIGHT_CURLY_BRACE;
      if (not closes or open.empty()) { continue; }
      const auto [at, groups] = open.back();
      open.pop_back();
      if (groups and out.size() > at + 2) {
        out.pop_back();
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(at));
      }
    }
    return out;
  }

  /// Whether "printed" writes a type out that "source" has the short form of: "(A, B)", "[T; n]", "A or B", "dyn A",
  /// "!".
  inline auto WritesOutATypeOf(spp::Str const &source, spp::Str const &printed) -> bool {
    const auto count = [](spp::Str const &text, spp::Str const &part) {
      auto n = 0uz;
      for (auto at = text.find(part); at != spp::Str::npos; at = text.find(part, at + 1)) { ++n; }
      return n;
    };
    for (auto const *type : {
           "std::tuple::Tup", "std::array::Arr", "std::variant::Var", "std::dynamic::Dyn", "std::never::Never"}) {
      if (count(printed, type) > count(source, type)) { return true; }
    }
    return false;
  }

  /// What is wrong with how "ast" prints, given how to parse one and its source (empty where its end is not known);
  /// nothing if it is right.
  auto PrintProblem(spp::asts::Ast const &ast, auto method, spp::Str const &source) -> spp::Str {
    const auto once = ast.ToString();
    const auto what = "\n  source:  " + source + "\n  printed: " + once;
    auto parser = spp::parse::ParserSpp(once);
    const auto again = (parser.*method)();
    if (again == nullptr or parser.ParseEof() == nullptr) { return "does not parse back" + what; }
    if (const auto twice = again->ToString(); TokensOf(twice) != TokensOf(once)) {
      return "prints another way" + what + "\n  again:   " + twice;
    }
    if (not source.empty() and not WritesOutATypeOf(source, once) and TokensOf(source) != TokensOf(once)) {
      return "has other tokens" + what;
    }
    return "";
  }

  /// "PrintProblem" of each part of the file "code" that prints: a declaration's own parts, as it never prints whole.
  inline auto PrintProblems(spp::Str const &code) -> spp::Vec<spp::Str> {
    using namespace spp::asts;
    using spp::parse::ParserSpp;
    using spp::utils::errors::ErrorFormatter;
    const auto file = spp::Shared<ErrorFormatter>(ErrorFormatter::ForFile(code, "main.spp"));
    const auto module = ParserSpp(spp::lex::Lexer(code).Lex(), file).Parse();
    auto problems = spp::Vec<spp::Str>();

    // Where an ast ends is for an error to underline, so "loop x { .. }" ends at its "x": its source is up to "end".
    const auto check = [&](Ast const *ast, auto method, const std::size_t end = 0) {
      if (ast == nullptr) { return; }
      const auto start = ast->PosStart();
      const auto source = end > start ? code.substr(start - file->PositionOf(0), end - start) : spp::Str();
      auto problem = PrintProblem(*ast, method, source);
      if (not problem.empty()) { problems.emplace_back(std::move(problem)); }
    };
    const auto check_generics = [&](GenericParameterGroupAst const *group) {
      if (group == nullptr or group->Params.empty()) { return; }
      check(group, &ParserSpp::ParseGenericParameterGroup, group->PosEnd());
    };

    const auto visit = [&](this auto const &self, Ast const &member) -> void {
      if (auto const *const fn = member.To<FunctionPrototypeAst>()) {
        check_generics(fn->GnParamGroup.get());
        check(fn->FnParamGroup.get(), &ParserSpp::ParseFunctionParameterGroup, fn->FnParamGroup->PosEnd());
        check(fn->ReturnType.Written.get(), &ParserSpp::ParseTypeExpression);
        auto const &body = fn->Impl->Members;
        for (auto i = 0uz; i < body.size(); ++i) {
          const auto end = i + 1 < body.size() ? body[i + 1]->PosStart() : fn->Impl->TokR.PosStart();
          check(body[i].get(), &ParserSpp::ParseStatement, end);
        }
      }
      else if (auto const *const cls = member.To<ClassPrototypeAst>()) {
        check_generics(cls->GnParamGroup.get());
        for (auto const &attribute : cls->Impl->Members) { self(*attribute); }
      }
      else if (auto const *const attribute = member.To<ClassAttributeAst>()) {
        check(attribute->Type.Written.get(), &ParserSpp::ParseTypeExpression);
        check(attribute->DefaultVal.get(), &ParserSpp::ParseExpression);
      }
      else if (auto const *const sup = member.To<SupPrototypeFunctionsAst>()) {
        check_generics(sup->GnParamGroup.get());
        check(sup->Name.get(), &ParserSpp::ParseTypeExpression);
        for (auto const &inner : sup->Impl->Members) { self(*inner); }
      }
      else if (auto const *const ext = member.To<SupPrototypeExtensionAst>()) {
        check_generics(ext->GnParamGroup.get());
        check(ext->Name.get(), &ParserSpp::ParseTypeExpression);
        check(ext->SuperCls.get(), &ParserSpp::ParseTypeExpression);
        for (auto const &inner : ext->Impl->Members) { self(*inner); }
      }
      else if (auto const *const cmp = member.To<CmpStatementAst>()) {
        check(cmp->Type.Written.get(), &ParserSpp::ParseTypeExpression);
        check(cmp->Value.Written.get(), &ParserSpp::ParseExpression);
      }
      else if (auto const *const type = member.To<TypeStatementAst>()) {
        if (type->Annotations.empty()) { check(type, &ParserSpp::ParseTypeStatement); }
      }
    };
    for (auto const &member : module->Impl->Members) { visit(*member); }
    return problems;
  }

  /// The body of each function in "code", as the block it is.
  inline auto BodiesOf(spp::Str const &code) -> spp::Vec<spp::Str> {
    using spp::utils::errors::ErrorFormatter;
    const auto file = spp::Shared<ErrorFormatter>(ErrorFormatter::ForFile(code, "main.spp"));
    const auto module = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex(), file).Parse();
    auto out = spp::Vec<spp::Str>();
    for (auto const &member : module->Impl->Members) {
      auto const *const fn = member->To<spp::asts::FunctionPrototypeAst>();
      if (fn == nullptr) { continue; }
      const auto start = fn->Impl->TokL.PosStart() - file->PositionOf(0);
      out.emplace_back(code.substr(start, fn->Impl->TokR.PosEnd() - file->PositionOf(0) - start));
    }
    return out;
  }

  /// Where two different values would be one: each token of each body in "code" is taken out, and swapped for others,
  /// in turn, and what that makes, if it parses, must have another key ("OpaqueKeyOf"). A part of an ast its walk does
  /// not visit is found this way, or a detail it does not say.
  inline auto KeyProblems(spp::Str const &code) -> spp::Vec<spp::Str> {
    using namespace spp::analyse;
    const auto scope = scopes::Scope(scopes::ScopeBlockName::FromParts("test", {}, 0), spp::Nullopt);
    const auto key_of = [&scope](spp::Str const &text) -> spp::Opt<scopes::CompKey> {
      try {
        auto parser = spp::parse::ParserSpp(text);
        const auto ast = parser.ParseExpression();
        if (ast == nullptr or parser.ParseEof() == nullptr) { return spp::Nullopt; }
        return utils::expr_parts::OpaqueKeyOf(*ast, scope);
      }
      catch (spp::parse::errors::SppSyntaxError const &) { return spp::Nullopt; }
    };

    auto problems = spp::Vec<spp::Str>();
    for (auto const &body : BodiesOf(code)) {
      const auto key = key_of(body);
      if (not key.has_value()) {
        problems.emplace_back("does not parse as a block: " + body);
        continue;
      }
      if (key != key_of(" " + body)) { problems.emplace_back("has two keys: " + body); }
      for (auto const &token : spp::lex::Lexer(body).Lex()) {
        const auto written = body.substr(token.Offset, token.Length);
        for (auto const *with : {" ", "-", "<", "and", "&", "cor", "zz", "Zz", "9_u8"}) {
          auto changed = body;
          changed.replace(token.Offset, token.Length, " " + spp::Str(with) + " ");
          const auto other = key_of(changed);
          if (key != other or TokensOf(changed) == TokensOf(body)) { continue; }
          problems.emplace_back("one key with \"" + spp::Str(with) + "\" for \"" + written + "\": " + body);
        }
      }
    }
    return problems;
  }

  /// The body of the function "module" opens with, printed.
  inline auto PrintedBody(spp::asts::ModulePrototypeAst const &module) -> spp::Str {
    return module.Impl->Members.front()->As<spp::asts::FunctionPrototypeAst>()->Impl->ToString();
  }

  /// The body of the function "code" opens with, printed, or its syntax error as plain text.
  inline auto PrintedBody(spp::Str const &code) -> spp::Str {
    using spp::utils::errors::ErrorFormatter;
    const auto file = spp::Shared<ErrorFormatter>(ErrorFormatter::ForFile(code, "main.spp"));
    try {
      return PrintedBody(*spp::parse::ParserSpp(spp::lex::Lexer(code).Lex(), file).Parse());
    }
    catch (spp::parse::errors::SppSyntaxError const &e) { return StripAnsi(e.what()); }
  }
}
