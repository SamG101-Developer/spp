module;
#include <spp/macros.hpp>

export module spp.analyse.utils.generic_inference;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.asts.meta.compiler_meta_data;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::utils::generic_inference, class GenericSolver);
use(spp::analyse::utils::generic_inference, struct Evidence);
use(spp::asts, struct Ast);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TypeIdentifierAst);
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::asts::meta, CompilerMetaData);

/// Solves the generic arguments of one use of a generic declaration: a call of a generic function, or a generic
/// type named with (or without) its arguments. Everything a parameter is offered is collected against that parameter
/// - its declaration, not its spelling - and reconciled once:
///
/// 1. What is given, in layers of precedence ("Give"): the arguments written at the use site, then whatever the
///    receiver, the enclosing "sup" block and a pinned "Self" bind. A name already given keeps its first binding.
/// 2. Equations ("Unify"): what was given for a parameter or attribute against its declared type, binding the
///    generics the declared type names, by identity ("UnifyTypeIds"). What the declaration's own scope
///    binds a parameter to already is that parameter's value.
/// 3. "Solve": the equations, then comp values' types and the constraints, repeated until nothing new is bound; then
///    the defaults; then conflicts and uninferred parameters are checked, the defaults are read in the use site's
///    terms, and both kinds of argument are checked against their parameters (comp types, type constraints).
/// 4. "TakeArgs": the solution, in parameter order. A type is held as its identity; only one given is kept as written.
SPP_EXP_CLS class spp::analyse::utils::generic_inference::GenericSolver {
public:
  GenericSolver(
    GenericParameterGroupAst const &params, Scope const &owner_scope,
    ScopeManager &sm, CompilerMetaData &meta);

  /// A solver for what a type name names ("Box", or a "use" or
  /// "type" alias): its parameters, owned by its scope. An alias's
  /// declared types (its class's attributes) are read through its
  /// target, so they name the alias's own parameters.
  GenericSolver(
    TypeSymbol const &type_sym, ScopeManager &sm, CompilerMetaData &meta);

  GenericSolver(GenericSolver const &) = delete;
  ~GenericSolver();
  auto operator=(GenericSolver const &) -> GenericSolver& = delete;

  /// Take in a layer of named arguments, below every layer already
  /// given. A "Self" argument (from a name an instantiation was
  /// keyed with) is the pinned "Self", only seen by the inference.
  auto Give(
    Vec<Unique<GenericArgumentAst>> args) -> void;

  /// Pin "Self" (parameter 0) to "type", below every layer already
  /// given: the call's receiver ("PinSelfToReceiver"). "emit" says
  /// whether it is part of the solution, and so of the instance's
  /// key, or only seen by the inference.
  auto PinSelf(
    Shared<TypeAst> type, bool emit) -> void;

  /// "Give" for a layer of bindings by identity (a match's): each
  /// under its parameter, a comp value spelled where the solver
  /// stands.
  auto Give(
    GenericSubst const &bindings) -> void;

  /// Record that "source" was given where "target" is declared.
  auto Unify(Shared<TypeAst> source, Shared<TypeAst> target) -> void;

  /// "Unify" for a function pack over a type pack ("..xs: Ts"): the
  /// list of its elements' types against "Ts", which binds the list.
  /// "site" is what an error points at.
  auto UnifyPack(Vec<Shared<TypeAst>> const &source_elems, Shared<TypeAst> const &target, Shared<TypeAst> site) -> void;

  /// Read every declared type the equations name through "reading"
  /// first: the parameters of a class whose attributes are matched,
  /// bound to those of an alias of it being solved.
  auto ReadDeclaredWith(
    GenericSubst reading) -> void;

  /// Everything given so far, as bindings of the parameters "params"
  /// declares, and of "Self" (0) where it is pinned; nothing when
  /// nothing was given.
  SPP_ATTR_NODISCARD auto KnownBindings() const -> Opt<GenericSubst>;

  /// Solve, raising on a conflict, an uninferred parameter, a comp
  /// argument of the wrong type or an unsatisfied constraint.
  auto Solve(
    Ast const &owner) -> void;

  /// The solution's instance key, as "Scope::ArgsIdOf" keys the
  /// arguments "TakeArgs" makes, built from the identities held
  /// rather than from arguments read back.
  SPP_ATTR_NODISCARD auto SolvedArgsId() const -> TypeId;

  /// The parameters the solution took from the call's arguments
  /// ("Unify"): bound, but neither given ("Give") nor defaulted. An
  /// argument naming one of these chose its parameter's type, rather
  /// than being held to it.
  SPP_ATTR_NODISCARD auto InferredParams() const -> Vec<std::uint64_t>;

  /// The solution, in parameter order, followed by the emitted
  /// names that are not parameters. A type not given is read back
  /// from its identity, recording what it means ("Scope::TypeAstOf"),
  /// so it needs no analysis to be read again.
  auto TakeArgs()
    -> Vec<Unique<GenericArgumentAst>>;

private:
  struct _TypeVal;
  struct _CompVal;
  struct _Entry;
  struct _Equation;

  GenericParameterGroupAst const *_Params;
  Scope const *_OwnerScope;
  ScopeManager *_Sm;
  CompilerMetaData *_Meta;
  Vec<Unique<_Entry>> _Entries;

  /// The entry for "Self" (parameter 0), in "_Entries", once it is
  /// given; it is no declared parameter, so is found here rather
  /// than by name.
  _Entry *_Self = nullptr;

  Vec<Unique<_Equation>> _Equations;
  Vec<Unique<GenericArgumentAst>> _Given;
  GenericSubst _DeclaredReading;

  bool _Trivial = false;

  /// Whether what is solved for is a type's name, not a function's call.
  bool _IsOfType = false;

  /// Whether any generic has been given / logged into the
  /// entries. This is used as an optimization to short-circuit
  /// out of search-operation methods.
  bool _AnyGiven = false;

  auto _Find(TypeIdentifierAst const &name) const -> _Entry*;
  auto _FindById(std::uint64_t pid) const -> _Entry*;
  auto _TakeSelf(bool emit) -> _Entry*;
  auto _EntryParamId(_Entry const &entry) const -> std::uint64_t;
  auto _EntryTypeId(_Entry const &entry) const -> TypeId;
  auto _EntryCompId(_Entry const &entry) const -> CompId;
  auto _ValCompId(_CompVal const &val) const -> CompId;
  auto _CompValOf(_Entry const &entry, CompId id, Shared<TypeAst> site) const -> _CompVal;
  auto _ShownCompVal(_CompVal const &val) const -> Shared<ExpressionAst>;
  auto _AstOf(_TypeVal const &val) const -> Shared<TypeAst>;
  auto _Bindings(Opt<_Entry const&> except = Nullopt) const -> GenericSubst;
  auto _OfferAll(GenericSubst const &inferred, Shared<TypeAst> const &site,
    FuncRef<bool(_Entry const &)> skip) -> bool;
  auto _OfferFrom(_Entry &entry, GenericSubst const &from, Shared<TypeAst> const &site) const -> bool;
  auto _Match(TypeAst const &source, TypeAst const &target) const -> GenericSubst;
  auto _MatchIds(TypeId given, TypeId declared) const -> GenericSubst;
  auto _SeedFromOwner() -> void;
  auto _ReadCompValues(
    Ast const &owner) -> bool;
  auto _ReadConstraints() -> bool;
  auto _SelfForDefault(GenericParameterAst const &param) const -> TypeId;
  auto _ApplyDefaults(
    Ast const &owner) -> void;
  auto _EnforceNoConflicts() const -> void;
  auto _EnforceAllInferred(Ast const &owner) const -> void;
  auto _CrossSubstitute() -> void;
  auto _CheckTypeArgConstraints(GenericSubst const &bindings) const -> void;
  auto _CheckCompArgTypes(GenericSubst const &bindings) const -> void;
  auto _CheckCompArgConstraints(GenericSubst const &bindings, Ast const &owner) const -> void;
};

namespace spp::analyse::utils::generic_inference {
  /// Check a type argument against its parameter's constraints
  /// ("GenericParameterAst::TypeConstraints"): each read with
  /// "bindings" (every argument of the use, the constraint written
  /// in "written_scope" and read in "sm"'s scope), and E78 where the
  /// argument does not meet one. "targets" is what is checked, the
  /// identity and the type an error shows for it: the argument, or
  /// each element of a pack's, whose constraints hold per element.
  SPP_EXP_FUN auto CheckTypeArgConstraint(
    GenericParameterAst const &param, Vec<Pair<TypeId, Shared<TypeAst>>> const &targets, Scope const &written_scope,
    GenericSubst const &bindings, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Check a comp argument ("value", given or inferred "at"; for a pack, its "elements" as given) against
  /// its parameter's constraint ("GenericParameterAst::
  /// GetCompConstraints"): each atom is read with "bindings" (every
  /// argument of the use, the atom written in "written_scope" and
  /// read in "sm"'s scope), folded, and E78 where one is false. An
  /// atom still naming a generic of an enclosing declaration does not
  /// fold here, and is not checked.
  SPP_EXP_FUN auto CheckCompArgConstraint(
    GenericParameterAst const &param, ExpressionAst const &value, Ast const &at,
    Vec<Shared<ExpressionAst>> const &elements, Scope const &written_scope,
    GenericSubst const &bindings, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The arguments written for "p_group", each named after the
  /// parameter it binds, in parameter order: a positional argument
  /// binds the next parameter not named by a keyword one, and a
  /// trailing variadic parameter takes the rest. A type pack's
  /// elements stay positional, after the named arguments (its list
  /// is keyed from them, "Scope::ArgsIdOf"); a comp pack's become
  /// its tuple (a lone argument naming a pack already is that
  /// tuple). "written" is not changed. Each comp argument is
  /// analysed against its parameter's type, read in "params_scope",
  /// where the parameters are declared ("comp_generics::
  /// ExpectCompParamTypes"); none when it is null.
  SPP_EXP_FUN auto NamedGnArgs(
    GenericArgumentGroupAst const &written, GenericParameterGroupAst const &p_group, Opt<Scope const&> params_scope,
    Ast const &owner, ScopeManager &sm, CompilerMetaData &meta) -> Unique<GenericArgumentGroupAst>;

  /// "NamedGnArgs" in place, for a group its owner gives up to be named ("TypeIdentifierAst"'s own).
  SPP_EXP_FUN auto NameGnArgsIn(
    GenericArgumentGroupAst &group, GenericParameterGroupAst const &p_group, Opt<Scope const&> params_scope,
    Ast const &owner, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Match what was given ("given", where the use is) against the type it
  /// was given for ("declared", where the declaration is), as an argument is
  /// matched against its parameter: the type itself, else a class it is
  /// superimposed as, else what a borrow of it forwards to. Whether one
  /// matched, and what it bound (a failed match keeps what it bound before it
  /// failed). Conventions are not part of it.
  SPP_EXP_FUN auto MatchGiven(
    TypeId given, Scope const &given_scope, TypeId declared, Scope const &declared_scope,
    bool check_constraints = true) -> Pair<bool, GenericSubst>;

  /// Give "solver" (over what "type_sym" names) the evidence a use
  /// site handed a type name ("TypeIdentifierAst::InferFrom"),
  /// below its written arguments: its equations, and its subject's
  /// one member of this class (E129 if more than one agrees with
  /// what was written; "site" is where that error points).
  SPP_EXP_FUN auto GiveEvidence(
    GenericSolver &solver, Evidence &&evidence, TypeSymbol const &type_sym, Ast const &site,
    ScopeManager const &sm) -> void;
}

/// What a type name's unwritten generic arguments are inferred from,
/// besides its written ones: what a use site knows, handed to the name
/// for its next analysis ("TypeIdentifierAst::InferFrom").
SPP_EXP_CLS struct spp::analyse::utils::generic_inference::Evidence {
  /// An object initializer's: each attribute's given type against
  /// the type it is declared with ("Box(val=1)" is a "Box[S32]").
  Vec<Pair<Shared<TypeAst>, Shared<TypeAst>>> Equations;

  /// The type of a value of the class: the one a destructure takes
  /// apart ("let Box(v) = b"), or an object's default ("Box(..b)").
  /// Its members of the class are the candidates.
  Shared<TypeAst> Subject;
};
