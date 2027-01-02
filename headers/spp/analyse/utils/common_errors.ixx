module;
#include <spp/macros.hpp>

export module spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.asts.site;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);

/// The checks every kind of expression or type position makes, that belong to
/// no one area: each raises its error where the check fails.
namespace spp::analyse::utils::common_errors {
  /// Ensure a primary expression is a valid type of primary expression; the
  /// token ".." can only be used in binary expressions, and types can only be
  /// used if they are zero-types.
  SPP_EXP_FUN auto RequirePrimary(
    ExpressionAst const &expr, ScopeManager const &sm,
    expr_utils::PrimaryExpressionOptions &&options = {}) -> void;

  /// Check no name is given twice (E14, on the first repeat and the name it
  /// repeats). "what" says what they name ("attribute").
  SPP_EXP_FUN auto RequireUniqueNames(
    Vec<IdentifierAst const*> const &names, StrView what) -> void;

  /// As above, for generics, which are named by types.
  SPP_EXP_FUN auto RequireUniqueNames(
    Vec<TypeAst const*> const &names, StrView what) -> void;

  /// Check an expression is an owned "Bool" (a borrow is not one), where a
  /// condition is read ("what": "loop", "pattern guard", ...).
  SPP_EXP_FUN auto RequireBool(
    ExpressionAst &expr, StrView what, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Raise that "value" (rooted at "sym", if any) would be moved out of
  /// the borrow it is reached through: pointing at where that borrow
  /// was made, or at the value when it has no symbol to say.
  SPP_EXP_FUN SPP_ATTR_NORETURN auto RaiseMovedOutOfBorrow(Ast const &value, Opt<VariableSymbol const&> sym) -> void;

  /// Check that a type is not a borrow type, ie a type with a "&" or "&mut"
  /// convention applied. This is used to enforce second-class borrow rules in
  /// the memory and type systems.
  SPP_EXP_FUN auto RequireNotBorrowed(
    TypeAst const &type, Ast const &at, StrView what, ScopeManager const &sm,
    bool deep = true) -> void;

  /// Another second-class borrow checker for types, but allowing for a separate
  /// "written" type to be passed in, for error reporting. Called by the above
  /// function with "shown" set to "type".
  SPP_EXP_FUN auto RequireNotBorrowed(
    TypeAst const &type, Ast const &at, Ast const &shown, StrView what,
    ScopeManager const &sm, bool deep = true) -> void;

  /// Check that a value of "type" holds no "dyn" type by value: a "dyn" type
  /// has no size, so it lives only behind a pointer. "at" is the use quoted,
  /// "what" names the position ("variable", "argument", ...). Behind a borrow,
  /// what it borrows may be a "dyn" type, but hold none ("&Box[dyn W]"). As
  /// "RequireNotAbstractByValue", a type written with a generic parameter is
  /// left to what binds it, unless "judge_substituted". "written" is the type
  /// as written, when "type" is its analysed (maybe substituted) copy.
  SPP_EXP_FUN auto RequireNoDynByValue(
    TypeAst const &type, Ast const &at, StrView what, Scope const &scope, bool judge_substituted = false,
    Opt<TypeAst const&> written = Nullopt) -> void;

  /// Check that a value of the written "type" (behind a borrow, what it
  /// borrows, as only a value can be borrowed) holds no abstract type by value:
  /// none can exist (E45). Called where a value is held: a variable, an
  /// attribute, a parameter, a return, an object initializer, a call's return.
  /// A type written with a generic parameter or "Self" is left to what binds
  /// it, unless "judge_substituted" (a value made or returned there).
  /// "written" is the type as written, when "type" is its analysed copy.
  SPP_EXP_FUN auto RequireNotAbstractByValue(
    TypeAst const &type, Ast const &at, Scope const &scope, bool judge_substituted = false,
    Opt<TypeAst const&> written = Nullopt) -> void;

  /// A value of "type" is held here ("what": a variable, a parameter, ...): "RequireNoDynByValue", and once sups are
  /// attached ("TypeDepth::kCheck", which it needs) "RequireNotAbstractByValue". Every value position asks both
  /// ("abstract-generic-arguments").
  SPP_EXP_FUN auto RequireHoldableByValue(
    TypeAst const &type, Ast const &at, StrView what, Scope const &scope, asts::meta::CompilerMetaData const &meta,
    bool judge_substituted = false, Opt<TypeAst const&> written = Nullopt) -> void;

  /// An object initializer of "type" ("written" as the author spelled it) fills every attribute not "given" with zero,
  /// as a default construction fills all of them (an array or a pointer has no attributes: it is all zero). E139 at
  /// "at" if that would leave a "NonNull" null anywhere inside, naming the path to it ("inner.pointer", "[].pointer"):
  /// it would be used, or freed, as a real pointer. A "RawBuf" (null, capacity 0) is the one valid zero holding one;
  /// an attribute with a default value is not zero-filled; a generic parameter is checked once bound, in an instance.
  SPP_EXP_FUN auto RequireNoZeroedNonNull(
    TypeAst const &type, TypeAst const &written, Vec<IdentifierAst const*> const &given, Ast const &at,
    Scope const &scope) -> void;

  /// Check that a symbol can be mutably borrowed, without as mutation failure
  /// based on the definitions mutability, and without a conflict of borrows,
  /// enforcing the law of exclusivity.
  SPP_EXP_FUN auto RequireMutablyBorrowable(
    VariableSymbol const &sym, Ast const &mutator, ScopeManager const &sm)
    -> void;

  /// Check a value ("ref" its type) is not itself a "&" borrow when "mutator" borrows it mutably: whatever it is
  /// reached through ("v[i]", a "&T"), the borrow says it is immutable here.
  SPP_EXP_FUN auto RequireNotRefBorrow(
    scopes::TypeRef const &ref, Ast const &value, asts::Site mutator)
    -> void;
}
