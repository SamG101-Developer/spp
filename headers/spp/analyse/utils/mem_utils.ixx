module;
#include <spp/macros.hpp>

export module spp.analyse.utils.mem_utils;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct ExpressionAst);

use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::mem_utils {
  /// Where a moved value goes. Staying in the frame, it is a name, a binding or a "case" here, which takes over the
  /// loans a holder of them has ("memory_state::TransferLoans"); escaping, it goes where they cannot be followed (a
  /// call's argument, "ret", "gen", a field of a new object, a capture).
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

    /// Whether the move is into a value still being built (set by "MoveIntoBuild").
    bool IntoBuild = false;

    /// Where a move goes: a holder of loans may only be moved where they follow it.
    MoveDest Dest = MoveDest::kEscapes;

    /// Whether the use writes the place rather than reading it (an assignment's left side).
    bool IsPlaceWritten = false;
  };

  /// Gigantic analysis set on the memory status of a value,
  /// based on how we are using it ("options"), and the current
  /// state of the symbol's memory information too. A range of
  /// memory-related errors can be raised.
  SPP_EXP_FUN auto ValidateSymbolMemory(
    ExpressionAst &value_ast, Ast const &move_ast,
    ScopeManager &sm, CompilerMetaData &meta,
    SymbolMemoryOptions const &options = {}) -> void;

  /// Move "value", checked as an expression already, into the value being built
  /// ("memory_state::ValueBuild"): an argument, an attribute of an object, an
  /// element of a tuple or array. "by" is what moves it.
  SPP_EXP_FUN auto MoveIntoBuild(
    ExpressionAst &value, Ast const &by, ScopeManager &sm,
    CompilerMetaData &meta, SymbolMemoryOptions options = {}) -> void;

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

  /// The symbol "meta.AssignmentTarget" names, read in "scope": the
  /// binding a "let" is declaring while its value is checked (not
  /// declared yet, so not found by name), else what the name finds.
  SPP_EXP_FUN auto AssignmentTargetSymbol(
    Scope const &scope, CompilerMetaData const &meta) -> VariableSymbol*;

  /// Whether "holder" is the binding a "let" is declaring: a loan it is given waits until it is declared
  /// ("Loan::Pending", "memory_state::ActivateLoans").
  SPP_EXP_FUN auto IsBeingDeclared(
    Opt<VariableSymbol const&> holder, CompilerMetaData const &meta) -> bool;

  /// The assignment target a "ret" analyses its value with ("$ret", a name no source can write): what the value
  /// lends leaves the function, which "IntoReturn" tells its checks.
  SPP_EXP_FUN auto ReturnTarget(std::size_t pos) -> Shared<IdentifierAst>;

  /// Whether the value being checked is made into a "ret" ("ReturnTarget").
  SPP_EXP_FUN auto IntoReturn(CompilerMetaData const &meta) -> bool;

  /// The holders of loans taken whole into "value": it, or what a literal or an
  /// object in it is built of ("(c, 1)", "W(f=c)"), whose loans go to what the value is put in ("TransferLoans"). Found
  /// before a binding is declared, which may shadow one ("let c = c").
  SPP_EXP_FUN auto HoldersMovedIn(
    asts::ExpressionAst const &value, Scope const &scope) -> Vec<VariableSymbol*>;

  /// A value leaving its function ("ret") carries no borrow of the frame it
  /// leaves: no part of it is a holder of loans whose type can
  /// hold them (a "FunRef" is copied out, so the move check does not see it).
  /// A closure made in the value itself is refused where it captures
  /// ("ClosureExpressionCaptureGroupAst").
  SPP_EXP_FUN auto RequireNoLoansLeave(
    asts::ExpressionAst const &value, asts::Ast const &site, ScopeManager const &sm) -> void;
}
