module;
#include <spp/macros.hpp>

export module spp.analyse.utils.fn_signatures;
import spp.asts.meta.compiler_meta_data;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::asts, struct FunctionParameterAst);
use(spp::asts, struct FunctionPrototypeAst);

use_alias(spp::asts::meta, CompilerMetaData);

/// Comparing function signatures: whether a new overload conflicts
/// with one already declared, and whether a method is a genuine
/// override of a super type's.
namespace spp::analyse::utils::fn_signatures {
  /// Check whether the new function prototype conflicts with a
  /// function of the same name on the same owner: one no call
  /// can tell apart from it, by its parameters, its block or
  /// its constraints. Two "fun f(&self) -> Void" conflict;
  /// "f[T: A](a: T)" and "f[T: B](a: T)" do not, nor does a
  /// method of "sup [T: A and B] X[T]" with one of "sup [T: A]
  /// X[T]" ("IsWithin"). The conflicting prototype and the scope
  /// it is declared in (another module's, for a "sup" block
  /// written elsewhere); both null for no conflict.
  SPP_EXP_FUN auto CheckForConflictingOverload(
    Scope const &this_scope, Opt<Scope const&> target_scope,
    FunctionPrototypeAst const &new_fn, ScopeManager &sm,
    CompilerMetaData &meta) -> Pair<FunctionPrototypeAst*, Scope const*>;

  /// Whether no call can tell "fn_a" and "fn_b" apart by what it
  /// writes: as many generics of each kind, the same return type,
  /// and their parameters paired by position, each pair of one
  /// type (either borrow), with no required one left unpaired. The
  /// pairs ("fn_a"'s, "fn_b"'s) when so, for "IsWithin" to order the
  /// two; none when a call can tell them apart. Their blocks and
  /// constraints are not read: "IsWithin" decides those.
  SPP_EXP_FUN auto CallsAlike(
    FunctionPrototypeAst const &fn_a, Scope const &scope_a,
    FunctionPrototypeAst const &fn_b, Scope const &scope_b)
    -> Opt<Pair<Vec<FunctionParameterAst const*>, Vec<FunctionParameterAst const*>>>;

  /// Whether "fn_a" accepts only calls "fn_b" accepts, its
  /// parameters "params_a" given what "params_b" are (by
  /// position; a null either side is skipped): its block is
  /// within "fn_b"'s ("sup_blocks::IsWithin"), each parameter's
  /// type binds the other's, and so does each of its own generics
  /// (by position), with the other's constraints, type and comp,
  /// met by what they are bound to (a borrow of either kind the
  /// same, as a call cannot choose between "&Bool" and "&mut
  /// Bool"). Both are read
  /// as their templates. Of two overloads a call takes alike,
  /// the one within the other is the narrower and is chosen;
  /// two each within the other conflict.
  SPP_EXP_FUN auto IsWithin(
    FunctionPrototypeAst const &fn_a, Vec<FunctionParameterAst const*> const &params_a,
    FunctionPrototypeAst const &fn_b, Vec<FunctionParameterAst const*> const &params_b) -> bool;

  /// The core of the override checker, checking whether "fn_a"
  /// (the override or implementation) has "fn_b"'s signature: the
  /// same parameters, and a return type that may narrow "fn_b"'s.
  /// Also used by overload resolution, where a derived method with
  /// a base method's signature hides it.
  SPP_EXP_FUN auto SameSignature(
    FunctionPrototypeAst const &fn_a, Scope const &scope_a,
    FunctionPrototypeAst const &fn_b, Scope const &scope_b) -> bool;

  /// Check whether the new function prototype is a genuine
  /// override of a method on a super type: the method on
  /// "target_scope" with the same signature, if any. This is used
  /// to ensure function overriding is a genuine match.
  SPP_EXP_FUN auto CheckForConflictingOverride(
    Scope const &this_scope, Opt<Scope const&> target_scope,
    FunctionPrototypeAst const &new_fn, ScopeManager &sm,
    CompilerMetaData &meta) -> FunctionPrototypeAst*;
}
