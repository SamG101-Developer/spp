module;
#include <spp/macros.hpp>

export module spp.analyse.utils.expr_parts;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.substitution;
import spp.utils.types;
import std;

use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);

/// What an expression is made of, at any depth: the statements and patterns of
/// a block, a "case", a closure or a loop included. A name the expression
/// declares itself ("n" in "{ let n = 1_u32 .. n }") is no part of it, as it
/// means nothing outside, so it is neither asked about nor replaced.
namespace spp::analyse::utils::expr_parts {
  /// Whether any part of "expr" satisfies a predicate. Each value is asked
  /// "value" before its parts, each name "comp_match", and each type written in
  /// it ("Self::N", "Some[T](...)") "owner", where given.
  SPP_EXP_FUN auto AnyCompPart(
    ExpressionAst const &expr, Func<bool(IdentifierAst const &)> const &comp_match,
    Func<bool(TypeAst const &)> const &owner = nullptr,
    Func<bool(ExpressionAst const &)> const &value = nullptr) -> bool;

  /// A copy of "written" as it is read elsewhere: each name and type in it
  /// replaced by what it is under "sub" ("type_resolution::ReadComp",
  /// "ReadType"). The copy is of nodes of its own, to be analysed for itself.
  SPP_EXP_FUN auto ReadExpr(
    ExpressionAst const &written, ExprSubst const &sub) -> Shared<ExpressionAst>;

  /// "expr" as an "Opaque" key: how it is built, and what each name, type and
  /// literal in it is where "scope" is, so two written differently that mean the
  /// same are one, and two written alike that do not are two.
  SPP_EXP_FUN auto OpaqueKeyOf(
    ExpressionAst const &expr, Scope const &scope) -> CompKey;
}
