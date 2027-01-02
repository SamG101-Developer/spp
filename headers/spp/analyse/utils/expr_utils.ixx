module;
#include <spp/macros.hpp>

export module spp.analyse.utils.expr_utils;
import spp.asts.site;
import spp.utils.types;
import std;
import sys;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct PostfixExpressionAst);
use(spp::asts::meta, struct CompilerMetaData);

namespace spp::analyse::utils::expr_utils {
  /// Options for fine-tuning how the primary expression checker works. Extend
  /// with more fields if required (to block other asts).
  SPP_EXP_CLS struct PrimaryExpressionOptions {
    bool AllowTypeAst = false;
  };

  /// A value read more than once, and also evaluated only once via "HoistOnce".
  /// The temporary it was bound to, and that temporary's name, which is read in
  /// its "place". Both null for a "place".
  SPP_EXP_CLS struct Hoisted {
    Unique<LetStatementInitializedAst> Let;
    Shared<IdentifierAst> Name;
  };

  /// Validate whether the use of a "primary expression" ast is genuinely valid
  /// in context. For example, ".." works in binary expressions ie ".. + pack",
  /// but not say as "f(..)".
  SPP_EXP_FUN auto IsPrimaryExprTypeValid(
    ExpressionAst const &expr, ScopeManager const &sm,
    PrimaryExpressionOptions &&options = {}) -> bool;

  /// What the condition "cond" binds where it is true, for what it leads
  /// into to declare (an "and"'s right operand, a body): an "is"'s bindings
  /// and the subject it narrows ("IsExpressionAst::Bound"), both operands'
  /// of an "and", through parentheses. Nothing else's: an "or" is true where
  /// either side may have failed to match, a "not" where it did not match.
  SPP_EXP_FUN auto BoundWhenTrue(
    ExpressionAst const &cond, CompilerMetaData const &meta) -> Vec<Shared<VariableSymbol>>;

  /// Whether an expression names existing storage: a variable, or a field path
  /// off one ("t", "t.items"). Anything else ("g()", "x?") makes a new value.
  SPP_EXP_FUN auto IsPlace(
    ExpressionAst const &value, Scope const &scope) -> bool;

  /// Whether "value" is a literal that names nothing, so reads the same wherever
  /// it is: a tuple or an array may name locals, or hold a call.
  SPP_EXP_FUN SPP_ATTR_NODISCARD auto IsPlainLiteral(ExpressionAst const &value) -> bool;

  /// Whether "value" is a literal with elements (an array or a tuple), which are
  /// typed by the slot it goes into where that is known: "[None, Some(val=1)]" is
  /// an array of "Opt[S32]" in a slot of one, and of "None" on its own.
  SPP_EXP_FUN SPP_ATTR_NODISCARD auto HasSlottedElements(ExpressionAst const &value) -> bool;

  /// "value" bound to a hidden name of its own, "<prefix>.<uid>", placed at
  /// "at": its "let", not analysed yet, and the name. Declared in "home", or
  /// where a temporary made in "scope" is ("Scope::TemporaryHome").
  SPP_EXP_FUN auto BindHidden(
    Unique<ExpressionAst> &&value, Ast const &at, StrView prefix, Scope &scope, bool is_mut = false,
    Scope *home = nullptr) -> Hoisted;

  /// Hoisting takes what would be a temporary, and materializes it, allowing
  /// multiple analysis passes to use the same named storage (a "place"). Needed
  /// for the middle of "a < b < c" for example, and several other places.
  SPP_EXP_FUN auto HoistOnce(
    ExpressionAst const &value, StrView uid_prefix, ScopeManager &sm,
    CompilerMetaData &meta, bool analyse = true) -> Hoisted;


  /// Get "tuple.i", un-analysed. This an element read off a tuple (or a pack,
  /// in a template) by position.
  SPP_EXP_FUN auto ElementAccess(
    ExpressionAst const &tuple,
    std::size_t index) -> Unique<PostfixExpressionAst>;

  /// A spread of a tuple expanded ("ExpandTupleSpread"): its elements, read off
  /// it where it is a place ("t", "self.items"), else off a temporary it is
  /// evaluated into once ("HoistOnce").
  SPP_EXP_CLS struct TupleSpread {
    /// "let $spread.<uid> = <tuple>", analysed, for an empty tuple that is no
    /// place ("..g()"): it has no elements, so whoever expands it runs this.
    /// Otherwise the first element does, before it is read ("BodyFacts::Lowered").
    Unique<LetStatementInitializedAst> Temp;

    /// "t.0", "t.1", ...: each element, read off the place or the temporary.
    Vec<Unique<ExpressionAst>> Elems;
  };

  /// What a spread of a tuple ("..t") stands for: its elements. A borrowed
  /// tuple ("t" a borrow) is expanded as the tuple it borrows. None for an open
  /// tuple (a template's pack, "Tup[Ts]"), which has no length to expand to, so
  /// stays a spread. E19 at "tok" for a value that is no tuple.
  SPP_EXP_FUN auto ExpandTupleSpread(
    ExpressionAst &tuple, asts::Site tok, ScopeManager &sm,
    CompilerMetaData &meta) -> Opt<TupleSpread>;

  /// Tell "member", a statement whose value nothing takes, before
  /// it is analysed: a "case" (through a block's final member)
  /// then lets its branches disagree on type, so a value in one is
  /// reported as discarded ("DiscardValue"), not as a
  /// type mismatch with the others, and a loop takes no value from
  /// its "exit"s (E142). Kept in "BodyFacts::Discarded".
  SPP_EXP_FUN auto MarkValueDiscarded(
    Ast const &member, CompilerMetaData const &meta) -> void;

  /// The value of "owner"'s member "i" goes nowhere: its type may
  /// not be "!must_use" (E95). A "case" or a block written as the
  /// member discards each value it ends on, in the block that ends
  /// on it.
  SPP_EXP_FUN auto DiscardValue(
    InnerScopeExpressionAst &owner, std::size_t i,
    ScopeManager const &sm, CompilerMetaData &meta) -> void;

  /// Whether "member", whose value goes nowhere, makes a temporary, to
  /// be dropped once made. Asked before "member" is checked: a field
  /// read off a temporary is told it is only read
  /// ("BodyFacts::ReadByBorrow").
  SPP_EXP_FUN auto DropsDiscarded(
    Ast &member, ScopeManager &sm, CompilerMetaData &meta) -> bool;
}
