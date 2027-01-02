module;
#include <spp/macros.hpp>

export module spp.analyse.utils.overload_resolution;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.packs;
import spp.asts.site;
import spp.asts.meta.compiler_meta_data;
import spp.utils.interner;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::errors, struct SemanticError);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::utils::overload_resolution, class OverloadSolver);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct ConventionAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FunctionCallArgumentGroupAst);
use(spp::asts, struct FunctionParameterAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct PostfixExpressionOperatorRuntimeMemberAccessAst);
use(spp::asts, struct TypeAst);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::overload_resolution {
  /// A function overload struct contains information about
  /// the scope/proto of the function, the "sup" scope it was
  /// reached through ("ReachedThrough", whose bound generics it
  /// inherits; null for a free function or an indirect callee), and
  /// a potential type-forwarding type too.
  SPP_EXP_CLS struct FnOverload {
    Scope const *FnScope = nullptr;
    FunctionPrototypeAst *Proto = nullptr;
    Scope const *ReachedThrough = nullptr;
    Shared<TypeAst> FwdType = nullptr;
  };

  /// How well an argument matched its parameter, best first: the
  /// same type, a type it widens into ("Some" into "Opt", "!" into
  /// anything), a type the argument chose by binding one of the
  /// callee's generics ("f[T](x: T)"), reached through forwarding, or
  /// taken by no parameter at all (a "Void" argument, which is no
  /// argument, "BindSlots"): a callee that takes the argument beats one
  /// that only leaves it out. Overloads are chosen by it
  /// ("OverloadSolver::Resolve").
  SPP_EXP_CLS enum class MatchRank : std::uint8_t { Exact, Widened, Bound, Forwarded, Unbound };

  /// Where one parameter's value comes from at a call, as the
  /// check of an overload decided it: arguments of the call (one,
  /// or a variadic parameter's pack of them), or a default made
  /// for it. Checking reads the call's arguments and never edits
  /// them; only the chosen overload's slots are applied to them
  /// ("ElaborateCall").
  SPP_EXP_CLS struct ParamSlot {
    /// The parameter this is for, in the prototype the call's
    /// arguments were bound against (a generic one's template).
    FunctionParameterAst const *Param = nullptr;

    /// The parameter's name, placed where its argument was written:
    /// the keyword the chosen overload's argument is given under.
    Shared<IdentifierAst> Name = nullptr;

    /// The indices of the arguments taken, in the call's group.
    Vec<std::size_t> Args = {};

    /// Whether this is the variadic parameter, taking the arguments
    /// as its elements ("Pack").
    bool IsPack = false;
    packs::GivenPack Pack;

    /// The default value, for a parameter the call left out.
    Unique<ExpressionAst> Default;

    /// The type of what the parameter is given; null for a pack,
    /// which is given a list ("Pack").
    Shared<TypeAst> Type = nullptr;

    /// Whether this is "self", whose argument takes the
    /// convention the prototype declares ("SelfConv").
    bool IsSelf = false;
    Unique<ConventionAst> SelfConv;

    /// Whether the value is handed over through its forwarding
    /// type ("&Vec[T]" to a "&View[T]" parameter).
    bool IsForwarded = false;

    /// How well what it is given matched. "self", and a default the
    /// call left to the callee, are no argument the call chose, so
    /// rank as exact.
    MatchRank Rank = MatchRank::Exact;
  };

  SPP_EXP_CLS struct PassedOverload {
    Scope const *FnScope;
    FunctionPrototypeAst *Proto;
    Vec<ParamSlot> Slots;

    /// What "Self" in the prototype's signature stands for at this
    /// call, by identity: the type the call was made on, unless the
    /// method was reached by forwarding or there is none, when it is
    /// the type owning the method. Decided once, for every reader of
    /// the call ("SubstituteSelfId"). Null for a call with no owning
    /// type (a closure).
    TypeId SelfId = nullptr;

    /// Whether the call was made on a value ("obj.method()"), whose
    /// receiver is the "self" argument resolution injected first.
    bool HasReceiver = false;
  };

  /// An overload that fits, as it is compared with the others that do
  /// ("BestRanked"): how each argument matched, and the parameter
  /// each went to (null for one that is not compared, "self").
  SPP_EXP_CLS struct RankedOverload {
    FunctionPrototypeAst const *Proto;
    Vec<MatchRank> Ranks;
    Vec<FunctionParameterAst const*> Params;
  };

  /// The overloads no other beats, as indices. One beats another
  /// when none of the arguments matched it worse ("MatchRank") and
  /// one matched it better, or, matching every argument alike, when
  /// it takes their count more tightly ("ArityLooseness"), or, alike
  /// in that too, when it is the narrower: within the other, its
  /// block and constraints accepting only calls the other's do
  /// ("fn_signatures::IsWithin"). Several left is an ambiguity
  /// ("RaiseAmbiguous"). For a call and for a function value alike.
  SPP_EXP_FUN auto BestRanked(
    Vec<RankedOverload> const &overloads) -> Vec<std::size_t>;

  /// E52 at "use", a "what" ("function call") that "attempted" leaves
  /// several overloads for.
  SPP_EXP_FUN auto RaiseAmbiguous(
    asts::Site use, StrView what, Vec<FunctionPrototypeAst const*> const &protos,
    StrView attempted) -> void;

  SPP_EXP_CLS struct FailedOverload {
    FunctionPrototypeAst *Proto;
    /// Why it was rejected, rendered only if it is shown (every
    /// candidate failing).
    Shared<errors::SemanticError const> Error;
    Str Reason;
  };

  /// One call as resolution reads it, decided once from its
  /// left-hand side: what is called, where its overloads are
  /// looked up, and the type the call was made on.
  SPP_EXP_CLS struct CallSite {
    /// The left-hand side as written ("f", "x.m", "T::m", "ns::f").
    ExpressionAst *Written = nullptr;

    /// The type owning the function ("x"'s type, "T"), the scope
    /// its overloads are found in, and its name.
    Shared<TypeAst> OwnerType;
    Scope const *OwnerScope = nullptr;
    Shared<IdentifierAst> FnName;

    /// The type the call was made on, if any: "Vec[Str]::new()" has
    /// "Vec[Str]", "obj.method()" has "obj"'s type (its owner), and
    /// a module-level "f()" has nothing.
    TypeAst const *CalledOn = nullptr;

    /// For a method called on a value ("obj.method()"), its member
    /// access (".method") and the value it is called on ("obj", the
    /// receiver); nullptr for every other call. A functor ("f(x)",
    /// which is "f.call_ref(x)") is a receiver with no access written.
    PostfixExpressionOperatorRuntimeMemberAccessAst const *MemberAccess = nullptr;
    ExpressionAst *Receiver = nullptr;

    /// Whether it is a method called on a value ("obj.method()").
    SPP_ATTR_NODISCARD auto IsMethod() const -> bool { return Receiver != nullptr; }
  };

  /// The overloads a call could resolve to: the named function's,
  /// or, for a callee naming none, the one the function type of
  /// a value called through it stands for ("IndirectFnType", a
  /// "FunRef[(S32,), S32]", whose prototype is
  /// "IndirectPrototypeOf"'s).
  SPP_EXP_CLS struct OverloadCandidates {
    Shared<TypeAst const> IndirectFnType;
    Vec<FnOverload> Overloads;
  };

  /// The type a static call's receiver, a generic class written
  /// without its arguments, stands for ("Vec" in "Vec::from(&[1, 2])"
  /// is "Vec[S32]"): each block written over the class that declares
  /// the method is a candidate, solved against the call's analysed
  /// arguments; one block left gives its pattern, solved. None when
  /// none is left (the receiver's own error then stands); more than
  /// one is E130.
  SPP_EXP_FUN auto InferTemplateReceiver(
    PostfixExpressionOperatorFunctionCallAst const &fn_call, TypeAst const &receiver, IdentifierAst const &fn_name,
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst>;

  /// Rewrite a call's arguments into what the chosen overload
  /// takes: one keyword argument per parameter, in parameter
  /// order, with the defaults, packs, "self" convention and
  /// forwarding calls its check decided. The analysed values are
  /// moved, not copied. Gives the order they are evaluated in, as
  /// positions in "args" ("ResolvedCall::RunOrder").
  SPP_EXP_FUN auto ElaborateCall(
    FunctionCallArgumentGroupAst &args,
    PassedOverload &overload,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> Vec<std::size_t>;

  /// One method a scope has under a name, once overrides are
  /// applied: the block declaring it ("sup $m ext FunXxx"), its
  /// prototype, and the "sup" scope it was reached through, whose
  /// generics it inherits.
  SPP_EXP_CLS struct MethodEntry {
    Scope const *FnScope;
    FunctionPrototypeAst *Proto;
    Scope const *ReachedThrough;
  };

  /// Every method "scope" has under "name": for a class, from each
  /// "sup" scope attached to it; for anything else, from itself. An
  /// override hides what it overrides - a method reached nearer the
  /// scope with the same signature as one further up - so what is
  /// left is what a call can reach, and an abstract method left is
  /// one nothing implements. Worked out once per scope and name.
  SPP_EXP_FUN auto MethodsOf(
    Scope const &scope, IdentifierAst const &name) -> Vec<MethodEntry>;

  /// The methods "block" (a "sup" scope) itself declares under a name, in
  /// order, reached through "block"; no override applied. Each is in its own
  /// "sup $name ext FunXxx" block ("fn_values::FnBlockOf"), and "mock" is that
  /// "$name" ("IdentifierAst::FnMockNameId").
  SPP_EXP_FUN auto MethodsDeclaredIn(
    Scope const &block, spp::utils::InternedId mock) -> Vec<MethodEntry>;

  /// The copy of "method" (one "MethodsOf" gives for some type) a
  /// call on a "receiver" reaches, made and required: the receiver's
  /// override of it if it has one, else the method itself, pinned to
  /// the receiver as a call pins it ("PinSelfToReceiver"), so it is
  /// compiled for the receiver's layout. Solved as "CheckCandidate"
  /// solves a call with no arguments of its own, so it is the copy a
  /// written call makes. Null when the receiver has no such method.
  SPP_EXP_FUN auto RequireMethodOn(
    MethodEntry const &method, TypeSymbol const &receiver,
    ScopeManager &sm, CompilerMetaData &meta) -> FunctionPrototypeAst*;

  /// What "scope" and the scopes around it bind their generics to, by identity:
  /// each parameter bound there (an instantiated "sup" block's, its class's) to
  /// its argument. Nearest first, so an inner binding of a parameter wins.
  SPP_EXP_FUN auto BoundGnsOf(Scope const &scope) -> scopes::GenericSubst;

  /// Given a function name and a scope, find all the function
  /// overloads that can be reached. This includes searching
  /// through scopes, handling generics, etc. All overloads
  /// are then processed for eligibility when calling.
  SPP_EXP_FUN auto GetAllFnScopes(
    IdentifierAst const &target_fn_name, Opt<Scope const&> target_scope,
    ScopeManager &sm, CompilerMetaData &meta) -> Vec<FnOverload>;
}

/// One call's overload resolution, as a solver: what is called
/// and the candidates it could be are found once, from the
/// call's left-hand side, before its arguments are analysed;
/// the arguments are then read against them twice - for the
/// types the candidates agree an argument must be, and (once
/// they are analysed) to check each candidate and choose one.
/// This dual pass allows for an argument to be a function call
/// itself, which may need return-type-overload resolution.
SPP_EXP_CLS class spp::analyse::utils::overload_resolution::OverloadSolver {
public:
  /// Find what "callee" (the call's left-hand side) names, and
  /// its candidates. A callee that names nothing is reported
  /// here.
  OverloadSolver(
    PostfixExpressionOperatorFunctionCallAst &fn_call, ExpressionAst &callee,
    ScopeManager &sm, CompilerMetaData &meta);

  ~OverloadSolver();
  OverloadSolver(OverloadSolver const &) = delete;
  auto operator=(OverloadSolver const &) -> OverloadSolver& = delete;

  /// For each argument of the call, the type every candidate
  /// expects there, or null. Read before the arguments are
  /// analysed, so an argument that is itself a call overloaded
  /// only on its return type, is resolved against it, like
  /// "h(g())".
  SPP_ATTR_NODISCARD auto ExpectedArgTypes() const -> Vec<Shared<TypeRef>>;

  /// For each generic argument of the call, the type every
  /// candidate's comp parameter has there, or null (and null for
  /// a type argument):
  /// the comp twin of "ExpectedArgTypes", read before the generic
  /// arguments are analysed, which are analysed against it.
  SPP_ATTR_NODISCARD auto ExpectedCompArgTypes() const -> Vec<Shared<TypeRef>>;

  /// Check each candidate against the analysed arguments, and
  /// choose the one the call makes: generic inference, type
  /// forwarding, argument validation, and disambiguation. A
  /// method's receiver is injected first (self). Called once
  /// per solver, as it takes the candidates. The second element
  /// is the function type of the indirect callee, or null
  /// for a call of a named function.
  auto Resolve() -> Pair<PassedOverload, Shared<TypeAst const>>;

  /// The most parameters any candidate has, not counting "self" or
  /// a variadic one: past that many arguments, only a variadic
  /// parameter takes more. Bounds the pack lengths a call spreading
  /// an open tuple is resolved for.
  SPP_ATTR_NODISCARD auto MaxParams() const -> std::size_t;

private:
  /// Check one candidate against the call, without editing the
  /// call: what it is as it matched, or why it does not. An
  /// error that is the call's own rather than the candidate's
  /// is raised.
  auto _Check(
    FnOverload &candidate) -> Expected<PassedOverload, FailedOverload>;

  PostfixExpressionOperatorFunctionCallAst &_Call;
  ScopeManager *_Sm;
  CompilerMetaData *_Meta;
  CallSite _Site;
  OverloadCandidates _Candidates;
};
