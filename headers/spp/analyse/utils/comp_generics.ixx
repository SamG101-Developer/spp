module;
#include <spp/macros.hpp>

export module spp.analyse.utils.comp_generics;
import spp.analyse.scopes.type_key;
import spp.asts.meta.compiler_meta_data;
import spp.utils.functions;
import spp.utils.interner;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::utils::comp_generics, struct CompTimeResolutionGuard);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct ObjectInitializerAst);
use(spp::asts, struct TypeAst);
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::comp_generics {
  /// Read a constant, such as "Buf::n" or "Box[S32]::n", and
  /// hand out the comp id. Either the value's identity (if
  /// foldable), so to something like "4_uz"; the member's own
  /// identity, where the constant exists but the value isn't
  /// plain (uses another parameter/holds something opaque/not
  /// foldable); or null. "declared_in" is the block a "Self::n"
  /// is written in, read where the owner's blocks do not declare
  /// the constant yet (they are not attached to it).
  SPP_EXP_FUN auto FindCompMemberId(
    TypeId owner, spp::utils::InternedId name, Opt<Scope const&> declared_in = Nullopt) -> CompId;

  /// The identity of the constant "name" named through "owner": its value's when the owner is closed and the constant
  /// can be read ("FindCompMemberId"), else the member itself ("CompKey::OfMember"), read once the owner is.
  SPP_EXP_FUN auto MemberCompId(
    TypeId owner, spp::utils::InternedId name, Opt<Scope const&> declared_in = Nullopt) -> CompId;

  /// Whether "name" is a runtime variable in "scope": anything but a comp generic, a "cmp" constant or a function. One
  /// that is not known there is not (naming it is an error of its own).
  SPP_EXP_FUN auto IsRuntimeName(IdentifierAst const &name, Scope const &scope) -> bool;

  /// Whether a comp value needs the "sup" scopes attached before
  /// it can be typed: it is more than a bare literal or name. A
  /// literal is typed by its suffix and a name by its declaration,
  /// once every name is declared; an operation ("n + 1_uz", the call
  /// "n.add(1_uz)"), a constant named through a type ("Foo::N")
  /// or a repeated array, whose element must be "Copy"
  /// ("[n; 2_uz]"), is found through the "sup" scopes, so it is
  /// analysed and type-checked only once they can be read.
  SPP_EXP_FUN auto NeedsSupScopesToType(
    ExpressionAst const &value) -> bool;

  /// Whether a comp value can be typed here, now: it needs no
  /// "sup" scopes, or they can be read ("CanReadValues"). One in
  /// a substituted type ("SkipSubstitutedConstraintChecks") was
  /// typed where it is written, and what it names ("own" in
  /// "Box[n=own(k)]") may not be found from here.
  SPP_EXP_FUN auto CanTypeValue(
    ExpressionAst const &value, CompilerMetaData const &meta) -> bool;

  /// The type an argument of a comp parameter is analysed against, read where "param" is declared; null if it has none
  /// of its own ("cmp n: T", or a variadic one).
  SPP_EXP_FUN auto ExpectedCompTypeOf(
    GenericParameterAst const &param, Scope const &params_scope) -> Shared<TypeRef>;

  /// Give each comp argument its parameter's type to be analysed against ("GenericArgumentAst::ExpectedCompType"),
  /// where the parameter it binds ("type_resolution::ParamsBoundByArgs") has one of its own ("cmp n: [Opt[U64]; 2_uz]",
  /// not "cmp n: T", nor a variadic one), read where "params" is declared.
  SPP_EXP_FUN auto ExpectCompParamTypes(
    GenericArgumentGroupAst const &args, GenericParameterGroupAst const &params,
    Scope const &params_scope) -> void;

  /// A comp value with a function call in it ("ct()", "n + ct()"),
  /// evaluated as a "cmp" statement's value is: the literal it
  /// folds to, running any "cmp fun" it calls, or an E3 for one
  /// that is no comp-time value (a runtime function's call). A
  /// call's key is its value already ("EvaluateKeyed"); one that
  /// is not, or an operation its key leaves unfolded
  /// ("1_uz / 0_uz"), is evaluated for the error it raises.
  /// Nullptr for anything else, before stage 7, or for a value
  /// naming a parameter still open, which each instantiation
  /// folds for itself.
  /// "value" is analysed already.
  SPP_EXP_FUN auto FoldCompCall(
    ExpressionAst &value, ScopeManager &sm, CompilerMetaData &meta) -> Unique<ExpressionAst>;

  /// Set whether a value can be worked out: from just before the "sup" blocks
  /// are matched, when every declaration has been found, as all a value needs
  /// from there on is asked for.
  SPP_EXP_FUN auto SetCanReadValues(bool can_read) -> void;
  SPP_EXP_FUN auto CanReadValues() -> bool;

  /// The part of a declaration being analysed now works out no value, as before
  /// one could be: a type naming one is left pending ("IsPending"), and analysed
  /// again by what comes back to it. What it asks for does.
  SPP_EXP_FUN auto HoldValuesBack() -> void;

  /// Whether calls are evaluated as they are keyed: once values can be read,
  /// but not while a key is only asked what it names ("IsOpen").
  SPP_EXP_FUN auto IsEvaluatingKeys() -> bool;

  /// Whether "id" holds a value that cannot be read yet ("Box[own(3_u32)]" in a
  /// signature). Such a type is not made, as what it is made under would not be
  /// what it is; the declaration naming it puts itself off
  /// ("on_demand::DeclPart::PutOff"), and is asked for once values can be read.
  SPP_EXP_FUN auto IsPending(TypeId id) -> bool;
  SPP_EXP_FUN auto IsPending(CompId id) -> bool;

  /// An analysed copy of "object", keyed in "scope", which knows its
  /// whole type and every attribute's value; null before
  /// values can be read.
  SPP_EXP_FUN auto AnalyseKeyed(ObjectInitializerAst const &object, Scope const &scope) -> Unique<ObjectInitializerAst>;

  /// Whether "value" names a parameter with no value where it is read, or a constant that cannot be read yet. Nothing is
  /// evaluated to say so.
  SPP_EXP_FUN auto IsOpen(ExpressionAst const &value, Scope const &scope) -> bool;

  /// The identity of the constant "sym"'s value, declared in "in".
  SPP_EXP_FUN auto ConstantCompId(VariableSymbol const &sym, Scope const &in) -> CompId;

  /// The value of a call naming nothing open, keyed as "id" in "scope"; null before calls can be evaluated, or while
  /// this one is being.
  SPP_EXP_FUN auto EvaluateKeyed(CompId id, ExpressionAst const &value, Scope const &scope) -> Shared<ExpressionAst>;

  /// "value" evaluated with a walk of its own over "scope" (analysed first if "analyse"), as a "cmp" statement's value,
  /// an array's repeat count and a call folded in place are: a "case" takes the first branch that matches, leaving the
  /// others' scopes unwalked. What the walk sets is put back, but the result, which is returned (null for none).
  SPP_EXP_FUN auto EvaluateIn(
    ExpressionAst &value, Opt<Scope&> scope, ScopeManager &sm, CompilerMetaData &meta, bool analyse = false)
    -> Unique<ExpressionAst>;

  /// Give a value read back from its identity ("Scope::CompAstOf")
  /// the type of "holder", which holds it: an identity says what a
  /// tuple's or an array's elements are, not what they are held as,
  /// so "[None, Some(val=1)]" reads back typed by its first element.
  /// Its elements get theirs from it in turn.
  SPP_EXP_FUN auto SettleValueType(
    ExpressionAst &value, VariableSymbol const &holder, Scope const &scope) -> void;

  /// The constant "sym" ("k", "ns::k", "Self::k") evaluated into "meta->CompTimeResult", read where "in" is (where it
  /// is declared): analysed first if stage 7 has not reached it. One with no value, or whose value reaches it again
  /// ("cmp a = b", "cmp b = a", "cmp a = Self::b"), has nothing to resolve to: an error at "at".
  SPP_EXP_FUN auto EvaluateConstant(
    VariableSymbol &sym, asts::Ast const &at, Opt<Scope&> in, ScopeManager &sm, CompilerMetaData &meta) -> void;
}

/// A "cmp" constant being resolved at compile time, for as long
/// as the guard lives, including when it is left by a thrown
/// error. A constant whose value reaches itself again - through a
/// name ("a") or through a type ("Self::a"), on one stack - is a
/// cycle with no value: "IsResolving" tells the reference that
/// would enter it again, which raises rather than recursing.
SPP_EXP_CLS struct spp::analyse::utils::comp_generics::CompTimeResolutionGuard {
  explicit CompTimeResolutionGuard(VariableSymbol const &sym);
  CompTimeResolutionGuard(CompTimeResolutionGuard const &) = delete;
  CompTimeResolutionGuard(CompTimeResolutionGuard &&) = delete;
  auto operator=(CompTimeResolutionGuard const &) -> CompTimeResolutionGuard& = delete;
  auto operator=(CompTimeResolutionGuard &&) -> CompTimeResolutionGuard& = delete;

  /// Whether "sym" is being resolved, further up the stack.
  SPP_ATTR_NODISCARD static auto IsResolving(VariableSymbol const &sym) -> bool;

private:
  spp::utils::functions::ScopedInsert<Set<VariableSymbol const*>> _Entry;
};
