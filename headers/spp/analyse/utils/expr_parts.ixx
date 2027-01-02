module;
#include <spp/macros.hpp>

export module spp.analyse.utils.expr_parts;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.substitution;
import spp.utils.interner;
import spp.utils.types;
import std;

use_alias(spp::analyse::scopes, CompKey);
use_alias(spp::analyse::scopes, ExprSubst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);

/// What an expression is made of, at any depth: the statements and patterns of
/// a block, a "case", a closure or a loop included. A name the expression
/// declares itself ("n" in "{ let n = 1_u32 .. n }") is no part of it, as it
/// means nothing outside, so it is neither asked about nor replaced.
namespace spp::analyse::utils::expr_parts {
  /// Goes through an expression's parts in the order they run. What is done at
  /// each is its own: "OnExpr" for a value, which goes on into it with "Parts",
  /// and "OnType" for a type. Either answers true to stop, and may replace the
  /// part. "OnCallee" is for what a call calls, a value like any other if not
  /// said. "OnMark" is told what else sets a node apart: its kind, a "mut", an
  /// operator, a name it declares, how many parts it has, or that one is missing.
  SPP_EXP_CLS struct PartVisitor {
    SPP_GCC_VTABLE_FIX_BASE
    using ReplaceExpr = FuncRef<void(Unique<ExpressionAst>)>;
    using ReplaceType = FuncRef<void(Shared<TypeAst>)>;

    virtual ~PartVisitor() = default;
    virtual auto OnExpr(ExpressionAst &part, ReplaceExpr replace) -> bool = 0;
    virtual auto OnCallee(ExpressionAst &part, const ReplaceExpr replace) -> bool { return OnExpr(part, replace); }
    virtual auto OnType(TypeAst const &type, ReplaceType replace) -> bool = 0;
    virtual auto OnMark(CompKey::Mark, std::uint64_t) -> void {}

  protected:
    /// Each part directly in "node", which has none of its own if it is a
    /// literal, a name or a token.
    auto Parts(asts::Ast &node) -> bool;

    /// The names the expression declares itself, in effect where this is.
    Vec<spp::utils::InternedId> _Own;
  };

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
}

SPP_GCC_VTABLE_FIX_IMPL(spp::analyse::utils::expr_parts::PartVisitor)
