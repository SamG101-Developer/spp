module;
#include <spp/macros.hpp>

export module spp.analyse.utils.comp_constraints;
import spp.analyse.scopes.type_key;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct GenericSubst);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::comp_constraints, struct UnmetCompAtom);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts::meta, struct CompilerMetaData);
use_alias(spp::analyse::scopes, CompId);

/// An atom of a comp parameter's constraint that an argument does not meet ("FindUnmetCompConstraint").
SPP_EXP_CLS struct spp::analyse::utils::comp_constraints::UnmetCompAtom {
  /// The atom as written, in the parameter's declaration.
  ExpressionAst const *Atom = nullptr;

  /// The atom as read with the arguments in, before folding or analysis ("32_u32 > 64_u32", "a > b").
  Shared<ExpressionAst> Read;

  /// The enclosing generic parameter the atom still names, whose constraints do not imply it; null when the atom
  /// folds to "false".
  VariableSymbol const *Enclosing = nullptr;

  /// For a pack, the element (by position in its list) the atom was checked as; none for anything else.
  Opt<std::size_t> Element;
};

/// Reasoning over comp generics' constraint atoms ("CompConstraintAtom") inside a generic, where an argument still
/// names the enclosing declaration's own parameters: what it needs must be implied by what that declaration states of
/// them. Syntactic, over comp keys: two atoms agree once normalised, with no arithmetic, since fixed-width arithmetic
/// wraps and a naive prover would be unsound ("a + 1 > b" is false at "a = U32::MAX").
namespace spp::analyse::utils::comp_constraints {
  /// What an atom, read with its arguments in, says by its key alone ("JudgeAtom").
  SPP_EXP_CLS enum class AtomVerdict : std::uint8_t {
    Met,      // it folds to "true", or names parameters whose constraints imply it
    Unmet,    // it folds to "false", or names parameters whose constraints do not imply it
    Undecided // it neither folds nor names a parameter by key: an opaque part ("is_pow2(16_uz)") only folding decides
  };

  /// Judge one atom as read ("read": a constraint atom with the arguments substituted in) by its key: folded, or, where
  /// it still names comp parameters (an enclosing declaration's, or another overload's in "IsWithin"), implied by
  /// those parameters' constraints. The one judgement both a use ("FindUnmetCompConstraint") and unification
  /// ("UnifyTypeIds", checking constraints) make.
  SPP_EXP_FUN auto JudgeAtom(
    CompId read) -> AtomVerdict;

  /// The first atom of "param"'s constraint ("GenericParameterAst::GetCompConstraints") an argument does not meet,
  /// as "type_compare::UnmetConstraint" is for a type's. Each atom is read with "bindings" (the arguments, the atom
  /// written in "written_scope" and read in "sm"'s scope) and folded: "false" is unmet. One still naming an enclosing
  /// generic's parameters is unmet unless their constraints imply it ("IsAtomImplied"). One naming none that does not
  /// fold here (a "cmp fun" call in a template) is left to each instance. A pack's holds per element: each atom is
  /// read with the pack bound to each element of its list in turn ("UnmetCompAtom::Element"); a forwarded pack's one
  /// element is the enclosing pack, implied by its own constraint. None when every atom is met, or for a pack not
  /// bound to a list. An atom naming one of "left_to_use" (by "ParamId", resolved in "written_scope") is not judged:
  /// a "sup" block's parameter only a call binds ("that_w" in "sup [cmp this_w: U32, cmp that_w: U32 and that_w >
  /// this_w] F[this_w] ext From[F[that_w]]") is checked where the call infers it, not as the block attaches.
  SPP_EXP_FUN auto FindUnmetCompConstraint(
    GenericParameterAst const &param, Scope const &written_scope, GenericSubst const &bindings,
    ScopeManager &sm, CompilerMetaData &meta, Vec<std::uint64_t> const &left_to_use = {}) -> Opt<UnmetCompAtom>;

  /// An atom in one canonical form, so two spellings of one condition are one identity: "x < y" is "y > x", "x <= y" is
  /// "y >= x", "==" and "!=" have their operands in one order, "b == true" is "b", and a negated comparison of integers
  /// or Bools ("(x > y) == false", as "(x > y).not" keys) is the opposite comparison ("y >= x"). Never a negated
  /// ordering of floats, since NaN makes "not (x > y)" differ from "x <= y". An "or" is normalised operand by operand.
  SPP_EXP_FUN auto NormaliseAtom(
    CompId atom) -> CompId;

  /// Whether "atom" is implied by "facts", both in the terms of the enclosing declarations' parameters: it is one of
  /// them once both are normalised, or it folds to "true" with the facts' equalities ("a == 4_u32") substituted in.
  /// "a > 5_u32" does not imply "a > 3_u32". An "and" is implied when each of its sides is.
  SPP_EXP_FUN auto IsAtomImplied(
    CompId atom, Vec<CompId> const &facts) -> bool;

  /// The comp generics "read" names that no argument binds where it is read ("scope"): the enclosing declarations'
  /// own parameters, whose constraints are what is known of them. Found by name, so one inside a "cmp fun" call
  /// ("is_pow2(c)", an opaque key) counts. Empty for an atom naming none.
  SPP_EXP_FUN auto GnCompParamsNamedBy(
    ExpressionAst const &read, Scope const &scope) -> Vec<VariableSymbol const*>;
}
