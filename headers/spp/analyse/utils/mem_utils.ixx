module;
#include <spp/macros.hpp>

export module spp.analyse.utils.mem_utils;
import spp.asts.site;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct ExpressionAst);

use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::mem_utils {
  /// Where a moved value goes. Staying in the frame, it is a name, a binding or a "case" here, which takes over the
  /// loans a holder of them has ("loan_utils::TransferLoans"), or a call's argument, whose call hands them on;
  /// escaping, it goes where they cannot be followed ("ret", "gen", a field of a new object, a capture).
  SPP_EXP_CLS enum class MoveDest : std::uint8_t { kEscapes, kStaysInFrame };

  /// What "ValidateSymbolMemory" checks and records for a use: everything by default.
  SPP_EXP_CLS struct SymbolMemoryOptions {
    /// Raise on a use of a value that has been moved.
    bool CheckMove = true;

    /// Raise on a use of a value that has been partially moved.
    bool CheckPartialMove = true;

    /// Raise on a move out of a borrowed context (an attribute of a borrow).
    bool CheckMoveFromBorrowedCtx = true;

    /// Record the use as a move.
    bool MarkMoves = true;

    /// Where a move goes: a holder of loans may only be moved where they follow it.
    MoveDest Dest = MoveDest::kEscapes;

    /// Whether the use writes the place rather than reading it (an assignment's left side).
    bool IsPlaceWritten = false;
  };

  /// A use that reads the value where it is.
  SPP_EXP_CON inline constexpr auto kRead = SymbolMemoryOptions{
    .CheckMoveFromBorrowedCtx = false, .MarkMoves = false};

  /// Check a use of "value_ast" against the memory of what it names, and record
  /// the move if it is one. "options" says what kind of use it is, and
  /// "move_ast" is what makes it.
  SPP_EXP_FUN auto ValidateSymbolMemory(
    ExpressionAst &value_ast, asts::Site move_ast,
    ScopeManager &sm, CompilerMetaData &meta,
    SymbolMemoryOptions const &options = {}) -> void;

  /// Move "value", checked as an expression already, into the value being built
  /// ("memory_state::ValueBuild"): an argument, an attribute of an object, an
  /// element of a tuple or array. "by" is what moves it.
  SPP_EXP_FUN auto MoveIntoBuild(
    ExpressionAst &value, asts::Site by, ScopeManager &sm,
    CompilerMetaData &meta, SymbolMemoryOptions const &options = {}) -> void;

  /// "place" (a place of "sym": the whole of it, or one part) taken
  /// apart by the bindings of a destructure or a pattern written at
  /// "by". Bound part by part, every owned part taken, it is moved,
  /// whole or as that part. Otherwise the parts the bindings skipped
  /// stay with it, partly moved, for its owner to drop: a destructure
  /// ("disarms") marks it taken apart, so its own "drop" never runs
  /// and the rest is dropped field by field; a "case" subject's match
  /// leaves it as the patterns did.
  SPP_EXP_FUN auto TakeApart(
    VariableSymbol const &sym, Ast const &place, Ast const &by,
    bool disarms, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Raise if the value "sym" holds has already been moved out, or is
  /// held on only some of the paths that met (E8), reported against
  /// "use", the expression reading it.
  SPP_EXP_FUN auto RaiseIfMoved(
    VariableSymbol const &sym, Ast const &use, Scope const &scope) -> void;

  /// "value", just moved or copied into the value being worked out
  /// ("CompilerMetaData::Value"), gives that value's holder the loans it holds:
  /// all of them if it was moved, a copy if it was copied, or is a part of a
  /// holder. Of a value leaving the function, none may be held: refused.
  SPP_EXP_FUN auto PassLoans(
    ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// End every borrow the generator "gen" yielded before, as "by" resumes it: one into its frame ("gen &a" of a local)
  /// is left pointing at whatever the frame does next, and two live "&mut" borrows of one element would alias. Each
  /// binding holding one is moved, so using it afterwards is an error, and holds nothing at all.
  SPP_EXP_FUN auto EndYields(
    VariableSymbol const &gen, asts::Site by, ScopeManager const &sm) -> void;

  /// What the value being worked out ("CompilerMetaData::Value") holds of a resume of "gen" (written "gen_ast") that
  /// gives a "result", yielding a "yield". A borrow is a loan on the generator until its next resume, drop or move, as
  /// it may point into its frame, or into what it borrows. A value is the generator's no more, but may hold what that
  /// does ("fs.iter_mov()" of a "Vec" of closures).
  SPP_EXP_FUN auto HoldYield(
    VariableSymbol const &gen, ExpressionAst &gen_ast, scopes::TypeRef const &yield, scopes::TypeRef const &result,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// "future" is awaited, giving a "result": what it borrowed goes to what holds that, if it can hold a borrow (a
  /// generator), and is free again otherwise.
  SPP_EXP_FUN auto EndFuture(
    VariableSymbol const &future, scopes::TypeRef const &result, ScopeManager const &sm,
    CompilerMetaData const &meta) -> void;
}
