module;
#include <spp/macros.hpp>

export module spp.analyse.utils.param_patterns;
import spp.utils.types;
import std;

use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionParameterGroupAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct StatementAst);

/// A parameter written as a pattern ("(a, b): (S32, S32)") is a
/// parameter of a hidden name, taken apart by the body's first
/// statement: "fun f((a, b): T) { .. }" is "fun f($0: T) { let (a, b)
/// = $0 .. }". So its value, its instances and its drops are a "let"'s.
namespace spp::analyse::utils::param_patterns {
  /// Move each pattern in "params" into a "let" at the start of
  /// "body". The hidden name is the parameter's place in the list and
  /// the names its pattern binds, so no written name is it, and an
  /// override has to bind the same ones ("SameSignature").
  SPP_EXP_FUN auto MoveIntoBody(
    FunctionParameterGroupAst &params, Vec<Unique<StatementAst>> &body) -> void;

  /// As above, for a closure's body, which is made a block when it is
  /// an expression.
  SPP_EXP_FUN auto MoveIntoBody(
    FunctionParameterGroupAst &params, Unique<ExpressionAst> &body) -> void;

  /// Check that no name a pattern in "body" binds is also a
  /// parameter's, or another pattern's: they were written in one list. Nor can
  /// any be a "cmp" generic's of the function, or of the block it is in: both
  /// are values in the one scope, and the generics come first.
  SPP_EXP_FUN auto CheckNames(
    FunctionParameterGroupAst const &params, Vec<Unique<StatementAst>> const &body,
    Opt<GenericParameterGroupAst const&> generics = Nullopt) -> void;

  /// The first statement of "body" that was written there, or none.
  SPP_EXP_FUN auto FirstWritten(
    Vec<Unique<StatementAst>> const &body) -> Opt<StatementAst const&>;
}
