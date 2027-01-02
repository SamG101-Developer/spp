module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.overload_resolution;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.instances;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.default_values;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.packs;
import spp.analyse.utils.self_type;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.sup_blocks;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_optional_ast;
import spp.asts.function_parameter_required_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.site;
import spp.asts.subroutine_prototype_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.per_compile;
import spp.utils.ptr;
import spp.utils.types;
import genex;
import sys;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::asts, Ast);
use_alias(spp::asts, AstClone);
use_alias(spp::asts, AstCloneShared);
use_alias(spp::asts, ConventionAst);
use_alias(spp::asts, ConventionMutAst);
use_alias(spp::asts, ConventionRefAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionCallArgumentAst);
use_alias(spp::asts, FunctionCallArgumentGroupAst);
use_alias(spp::asts, FunctionCallArgumentKeywordAst);
use_alias(spp::asts, FunctionCallArgumentPositionalAst);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterGroupAst);
use_alias(spp::asts, FunctionParameterOptionalAst);
use_alias(spp::asts, FunctionParameterRequiredAst);
use_alias(spp::asts, FunctionParameterSelfAst);
use_alias(spp::asts, FunctionParameterVariadicAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, GenericParameterAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorFunctionCallAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, PostfixExpressionOperatorStaticMemberAccessAst);
use_alias(spp::asts, SubroutinePrototypeAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::overload_resolution {
  namespace {
    /// A scope's methods by name, with what they were read off: the
    /// generation last known current, and the super scopes they were
    /// gathered from ("type_members::GetUnimplementedAbstractMethods"
    /// keeps its answer the same way).
    struct MethodTable {
      /// The "GetSupScopes" answer "Sups" was read from (a class's): its "Token", to tell when it is rebuilt.
      Shared<void const> From;
      Vec<Scope*> Sups;
      Map<std::uint32_t, Vec<MethodEntry>> ByName;
    };
  }

  /// Reject the first keyword argument naming no parameter,
  /// reported against the first parameter (or the argument
  /// itself, when there are none).
  static auto EnforceFnArgNamesKnown(
    Vec<Shared<IdentifierAst>> const &param_names, Vec<IdentifierAst*> const &arg_names,
    FunctionParameterGroupAst const &params) -> void;

  /// Stable: a table is held while its methods are compared,
  /// which can read (and add) another scope's. The method
  /// tables map a scope to its "MethodTable".
  static auto _MethodTables() -> StableMap<Scope const*, MethodTable>&;

  /// Given the different ways a function call might arrive,
  /// we have different behaviour to get its type, scope and
  /// name. For example, "x.m(a)" needs to run inference for
  /// the type, where-as "T::m(a, x)" already has it.
  static auto GetFnOwnerTypeAndFnName(
    ExpressionAst const &lhs, ScopeManager &sm, CompilerMetaData &meta)
    -> Tup<Shared<TypeAst>, Scope const*, Shared<IdentifierAst>>;

  /// Given a written expression being called, for example
  /// "a.b.c()", the "written" part is "a.b.c". Relevant
  /// information is extracted to form a "call site" object.
  static auto CallSiteOf(
    ExpressionAst &written, ScopeManager &sm,
    CompilerMetaData &meta) -> CallSite;

  /// Give a method call its receiver as the "self" argument.
  /// For "x.m(a)", it is checked as "T::m(self=x, other=a)",
  /// ie "x" is the receiver. A method reached via forwarding
  /// is invoked on the forwarded to value. So for the call
  /// "vector.index_ref(0_uz)", it extends with forwarding to
  /// becomes "vector.fwd_ref().index_ref(0_uz)" which then
  /// translates into the call "View::index_ref(vector, 0_uz)"
  static auto InjectReceiver(
    PostfixExpressionOperatorFunctionCallAst const &fn_call,
    CallSite const &site, CompilerMetaData const &meta) -> void;

  /// Each indirect callee's prototype, by its function type's
  /// identity: built from the type alone, so shared by every call.
  static auto _IndirectPrototypes() -> Map<TypeId, Unique<FunctionPrototypeAst>>&;

  static auto CreateIndirectPrototype(
    TypeAst const &expr_ty, Scope const &scope)
    -> Unique<FunctionPrototypeAst>;

  /**
   * The prototype a value of function type "fn_type" is called indirectly as: its parameters and return type, made
   * once per type. Null for a type that carries neither, or names nothing here.
   */
  static auto IndirectPrototypeOf(
    TypeAst const &fn_type,
    Scope const &scope)
    -> FunctionPrototypeAst*;

  /// Based on the function call at a provided call site,
  /// retrieve all the overload candidates that could match
  /// the call (by symbol name, no argument checks yet).
  static auto RetrieveAllOverloads(
    CallSite &site, ScopeManager &sm,
    CompilerMetaData &meta) -> OverloadCandidates;

  /// The list "fn_proto"'s pack is, where what it is called on says ("..args: Ts" of "sup [..Ts] P[Tup[Ts]]" called on
  /// a "P[(S32,)]"), read off "bindings", which the receiver gave. None where the call gives it, or its length is
  /// unknown.
  static auto ReceiversPack(
    FunctionPrototypeAst const &fn_proto, Scope const &fn_scope, Opt<scopes::GenericSubst> const &bindings)
    -> Opt<Vec<TypeId>>;

  /// The generics of a "sup" block that a candidate was written
  /// in, bound by matching the block's pattern against the type
  /// the call was made on. For example, "sup [U] Vec[U]" called
  /// on a "Vec[S32]" binds "U=S32".
  static auto ReceiverGns(
    Opt<Scope const&> fn_scope, Opt<TypeAst const&> receiver,
    ScopeManager const &sm) -> GenericSubst;

  /// The first argument its parameter in "entry" (uninstantiated) cannot
  /// take: one given for a parameter naming generics that does not match its
  /// shape, as inference matches it ("MatchGiven"), or one a concrete
  /// parameter is not assignable from. Null when each fits; a pack, a default,
  /// "self" and a bare generic are not checked here.
  static auto FindMisfitSlot(
    MethodEntry const &entry, Vec<ParamSlot> const &slots, Scope const &scope) -> ParamSlot const*;

  /// Decide what "Self" means at this function call. Either
  /// the type of "x" in "x.m(a)", "Type" in "Type::m(a)", or
  /// for forwarding calls, the forward type - "View[T]" for
  /// "Vec[T]" etc.
  static auto CallSelf(
    FnOverload const &candidate, CallSite const &site,
    ScopeManager const &sm) -> Shared<TypeAst>;

  /// After using "CallSelf" to determine the true value for
  /// "Self" for a function call, accounting for forwarding too,
  /// pass this value for Self into the generic solver. This
  /// allows "Self" to be bound to the implementer when called
  /// as a base class method, for example, "Clone::clone"
  /// returning "Self", called on "Str", needs to return "Self".
  /// Also applies to parameter types, and when nested as generic
  /// args, so goes into the solver.
  static auto PinSelfToReceiver(
    Scope const &fn_scope,
    Shared<TypeAst> const &call_self, generic_inference::GenericSolver &solver,
    ScopeManager const &sm) -> void;

  /// The type every candidate expects at one place ("type_of(c,
  /// candidate)"), when each has a concrete one there and they all
  /// agree; else null (an argument then decides it for itself).
  /// In the static form, "Type::method(receiver)", the receiver is written as an ordinary argument and nothing has
  /// checked it yet: it has to be the type the method was reached through, or one extending it. A "Self" or generic
  /// receiver names nothing concrete to hold it to.
  static auto CheckStaticReceiver(
    FunctionParameterSelfAst const &self_param, FunctionCallArgumentAst const &arg, CallSite const &site,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  static auto AgreedType(
    Vec<FnOverload> const &candidates,
    FuncRef<TypeAst const*(std::size_t, FnOverload const&)> type_of) -> Shared<TypeRef>;

  /// Create a list of "param slots", which bind each argument
  /// to the correct corresponding parameter, by keyword,
  /// then positionals left over. A variadic parameter swallows
  /// all the left over arguments should it exist, as a tuple.
  /// No args in the variadic leaves "..Ts" as (), not
  /// uninferred. Optional parameters with no arguments get the
  /// default value, but generically substituted ("A()" =>
  /// "GlobalAlloc()" etc.). The slots are in parameter order,
  /// which LLVM matches by position.
  static auto BindSlots(
    PostfixExpressionOperatorFunctionCallAst const &fn_call,
    FunctionPrototypeAst const &fn_proto, Opt<GenericSubst> const &bindings,
    Scope const &callee_scope,
    ScopeManager &sm, CompilerMetaData &meta) -> Vec<ParamSlot>;

  /**
   * Once the instantiation has a parameter per element of its pack ("monomorphization::ExpandClosedPack"), the
   * pack's slot is one slot per element, each the argument it is, convention and all: so each is checked against
   * its parameter (an owned pack given "&a" is a convention mismatch, as "f[T](x: T)" given "&a" is), ranked, and
   * passed as an argument of its own. A prototype still variadic (a template forwarding its pack, an FFI function)
   * keeps the slot.
   */
  static auto SplitPackSlot(
    Vec<ParamSlot> &slots, FunctionPrototypeAst const &instance,
    FunctionCallArgumentGroupAst const &fn_args, ScopeManager &sm, CompilerMetaData &meta) -> void;

  /**
   * Where a slot's value is written, for an error: its argument (convention included), the first of a pack's, its
   * default, or for an empty pack the parameter's name.
   */
  static auto SlotSite(
    ParamSlot const &slot,
    FunctionCallArgumentGroupAst const &fn_args)
    -> Ast const&;

  /**
   * Solve the candidate's generics from what each parameter (except "self") is given, each pointed at where it came
   * from so a conflict names it rather than "<generated code>", against the parameter's declared type. The solver
   * holds the solution to the generic constraints, read from it as its identity or as arguments.
   */
  static auto InferAllGns(
    FunctionPrototypeAst const &fn_proto,
    FunctionCallArgumentGroupAst const &fn_args,
    Vec<ParamSlot> const &slots,
    Ast const &owner,
    generic_inference::GenericSolver &solver,
    ScopeManager &sm)
    -> void;

  /**
   * Check the call's keyword argument names against the candidate's parameter names, in both directions: no
   * argument may name a parameter that does not exist, and no required parameter may go unnamed. The first is
   * checked again after "BindSlots" because a parameter whose type substitutes to "Void" has been stripped since.
   * @param func_params The candidate's parameter group, used as the error's context when it has no parameters.
   * @param func_param_names Every parameter's name.
   * @param func_param_names_req The required parameters' names.
   * @param func_arg_names The call's keyword argument names.
   * @param fn_call The call being checked, used as the error's context for a missing argument.
   */
  static auto CheckArgNamesAgainstParams(
    FunctionParameterGroupAst const &func_params,
    Vec<Shared<IdentifierAst>> const &func_param_names,
    Vec<Shared<IdentifierAst>> const &func_param_names_req,
    Vec<IdentifierAst*> const &func_arg_names,
    PostfixExpressionOperatorFunctionCallAst const &fn_call)
    -> void;

  /**
   * Check what each parameter is given against its type, recording the coercions the chosen overload's arguments
   * will need rather than applying them: "self" taking the declared convention, and a value handed over through its
   * forwarding type. The call's arguments are only read.
   * @param fn_call The call being checked, the context of a missing-argument error.
   * @param fn_proto The candidate, instantiated; its "Void" parameters are stripped.
   * @param fn_scope The scope the candidate resolves its types in.
   * @param fn_args The call's arguments.
   * @param slots What each parameter is given, updated with the coercions.
   * @param self_id What "Self" stands for at this call ("PassedOverload::SelfId").
   * @param template_scope The scope the candidate's template declares its parameters in.
   * @param inferred The candidate's generics inferred from the arguments ("GenericSolver::InferredParams").
   * @param site The call.
   * @param sm The scope manager, positioned at the call site.
   * @param meta Associated metadata.
   */
  static auto ValidateArgsMatchParams(
    PostfixExpressionOperatorFunctionCallAst const &fn_call,
    FunctionPrototypeAst const &fn_proto,
    Scope const &fn_scope,
    FunctionCallArgumentGroupAst const &fn_args,
    Vec<ParamSlot> &slots,
    TypeId self_id,
    Scope const &template_scope,
    Vec<std::uint64_t> const &inferred,
    CallSite const &site,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> void;

  /**
   * Narrow a set of matching overloads to the one whose return type the context asked for. Done separately from the
   * per-candidate matching above so that a call with no return-type match still reports the argument mismatches it
   * had, rather than an empty candidate set. Only an unambiguous single match narrows; anything else is left alone
   * for the ordinary ambiguity reporting to deal with.
   * @param pass_overloads The overloads that matched on arguments, narrowed in place.
   * @param sm The scope manager, positioned at the call site.
   * @param meta Associated metadata, carrying the requested return type.
   */
  static auto NarrowByReturnType(
    Vec<PassedOverload> &pass_overloads,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> void;

  /**
   * How loosely a prototype takes its arguments' count, for overloads matching every argument alike: at a fixed
   * arity (0), through a variadic parameter of one element type, concrete or generic ("..x: S32", "..x: T", 1), or
   * through one over a generic pack, taking any mix of types ("..x: Ts", 2). Read off the template: an
   * instantiation drops the generics it binds.
   */
  static auto ArityLooseness(
    FunctionPrototypeAst const &proto)
    -> std::uint8_t;

  /**
   * Keep the overloads no other beats ("BestRanked"), an argument a variadic parameter takes ranked as that parameter.
   * @param pass_overloads The overloads that matched, narrowed in place.
   * @param arg_count The number of the call's arguments (its receiver included).
   */
  static auto SelectBestRanked(
    Vec<PassedOverload> &pass_overloads,
    const std::size_t arg_count)
    -> void;

  static auto ManageMatchedOverloads(
    PostfixExpressionOperatorFunctionCallAst const &fn_call,
    Vec<PassedOverload> const &pass_overloads,
    Vec<FailedOverload> const &fail_overloads,
    FunctionCallArgumentGroupAst const &arg_group,
    const bool has_receiver,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> void;

  /// The core checker to see if a function prototype is
  /// compatible with the function call made against it as a
  /// candidate. Explicit generics from the call + sup enclosing
  /// generics + argument->parameter generic inference are
  /// combined in the generic solver to instantiate a possibly
  /// generic function. Each parameter/argument pair is then
  /// checked for compatibility/availability (number of
  /// arguments vs parameters must be compatible too).
  static auto CheckCandidate(
    PostfixExpressionOperatorFunctionCallAst const &fn_call,
    FnOverload &candidate, CallSite const &site, const bool is_indirect,
    ScopeManager &sm, CompilerMetaData &meta) -> PassedOverload;

  /**
   * Whether "error" is an "E".
   */
  template <typename E>
  static auto IsError(
    errors::SemanticError const &error)
    -> bool;

  /**
   * Why an error a candidate's check raised passes the candidate over, as "no valid signatures" lists it; none for
   * an error that is the call's own, which is raised as it is.
   */
  static auto RejectionReasonOf(
    errors::SemanticError const &error)
    -> Opt<StrView>;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::EnforceFnArgNamesKnown(
  Vec<Shared<IdentifierAst>> const &param_names, Vec<IdentifierAst*> const &arg_names,
  FunctionParameterGroupAst const &params) -> void {
  // Loop through each arg name, and raise an error if
  // there is not a parameter that can match the argument's
  // name.
  for (auto arg_name : arg_names) {
    if (genex::any_of(param_names, [arg_name](auto const &p) { return *p == *arg_name; })) { continue; }
    auto const &param_ctx = params.Params.empty()
      ? static_cast<Ast const&>(*arg_name)
      : static_cast<Ast const&>(*params.Params[0]);

    Raise<errors::SppArgumentNameInvalidError>(
      ERR_ARGS(param_ctx, StrView("fn param"), *arg_name, StrView("fn arg")));
  }
}

auto spp::analyse::utils::overload_resolution::_MethodTables() -> StableMap<Scope const*, MethodTable>& {
  static auto tables = spp::utils::PerCompile<StableMap<Scope const*, MethodTable>>();
  return *tables;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::GetFnOwnerTypeAndFnName(
  ExpressionAst const &lhs, ScopeManager &sm, CompilerMetaData &meta)
  -> Tup<Shared<TypeAst>, Scope const*, Shared<IdentifierAst>> {
  using member_lookup::RaiseMissingIdentifierAndClosestOptions;

  // Define some expression casts that are used commonly.
  const auto postfix_lhs = lhs.To<PostfixExpressionAst>();
  const auto runtime_field = postfix_lhs
    ? postfix_lhs->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>()
    : nullptr;
  const auto static_field = postfix_lhs
    ? postfix_lhs->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>()
    : nullptr;

  // Specific casts.
  const auto postfix_lhs_as_type = postfix_lhs ? postfix_lhs->Operand().To<TypeAst>() : nullptr;
  const auto lhs_as_ident = lhs.To<IdentifierAst>();

  // Variables that will be set in each branch, and
  // returned. These are used to determine what variation
  // of function call is being performed.
  auto fn_owner_type = Shared<TypeAst>(nullptr);
  auto fn_owner_scope = static_cast<Scope const*>(nullptr);
  auto fn_name = Shared<IdentifierAst>(nullptr);

  // Runtime access into an object: "object.method()".
  // No namespacing involved.
  if (postfix_lhs != nullptr and runtime_field != nullptr) {
    fn_owner_type = postfix_lhs->Operand().InferType(sm, meta);
    fn_name = runtime_field->Name;

    // A "dyn" value's methods are those of the type it is written over ("W" for "dyn W"), called with "Self" as that
    // type: the overload is chosen as for a "W", and the call through "dyn" picks the real type's copy at run time.
    const auto lhs_ref = TypeRef::Of(*fn_owner_type, *sm.CurrentScope);
    if (const auto target = type_members::DynTargetOf(lhs_ref, *sm.CurrentScope); target.Symbol != nullptr) {
      fn_owner_type = target.AstIn(*sm.CurrentScope)->WithConvention(AstClone(fn_owner_type->GetConvention()));
    }
    fn_owner_scope = sm.CurrentScope->FindTypeSymbol(FromPtr(fn_owner_type.get()))->LinkedScope;
  }

  // Static access into a type: "Type::method()" or
  // "ns::Type::method()".
  else if (static_field != nullptr and postfix_lhs_as_type != nullptr) {
    fn_owner_type = AstCloneShared(postfix_lhs_as_type);
    fn_name = static_field->Name;
    fn_owner_scope = sm.CurrentScope->FindTypeSymbol(FromPtr(fn_owner_type.get()))->LinkedScope;
  }

  // Direct access into a namespaced free function:
  // "std::io::print(variable)".
  else if (postfix_lhs != nullptr and static_field != nullptr) {
    fn_owner_scope = sm.CurrentScope->FindNsScope(*postfix_lhs->Lhs);
    fn_name = static_field->Name;

    // Add a name check here because we need to get
    // the type off of it before it is even analysed. The
    // namespace's own: "ns::f" reaches nothing its parents
    // declare, so neither does a suggestion.
    const auto fn_owner_sym = fn_owner_scope->FindVarSymbol(FromPtr(fn_name.get()), true);
    if (fn_owner_sym == nullptr) {
      RaiseMissingIdentifierAndClosestOptions(*fn_name, fn_owner_scope->GetAllVarSymbols(true), {});
    }

    // One the namespace imported is declared where its "use"
    // found it.
    auto const &target = *fn_owner_sym->UseTarget();
    fn_owner_type = target.Type;
    if (fn_owner_sym->IsImport()) { fn_owner_scope = target.ScopeDefinedIn; }
  }

  // Direct access into a non-namespaced function:
  // "function()":
  else if (lhs_as_ident != nullptr) {
    // It must be a variable symbol, not a namespace symbol.
    const auto sym = sm.CurrentScope->FindVarSymbol(FromPtr(lhs_as_ident));
    if (sym == nullptr) {
      RaiseMissingIdentifierAndClosestOptions(
        *lhs_as_ident, sm.CurrentScope->GetAllVarSymbols(), {});
    }
    fn_name = AstCloneShared(lhs_as_ident);

    // A name declared inside the function (a function-type
    // variable) is a value being called, not a module function
    // spelled the same. A function found nearer than the module
    // (a method of the type being extended, through its "sup"
    // scope) is not a bare call's target: the module's function
    // of that name is, if it has one, looked up where it is
    // declared (through a "use" import, its target's scope).
    const auto mod_scope = sm.CurrentScope->GetParentModule();
    auto mod_sym = mod_scope != nullptr ? mod_scope->FindVarSymbol(FromPtr(lhs_as_ident)) : nullptr;
    if (mod_sym != nullptr and mod_sym->IsCompTime() and (sym == mod_sym or sym->Kind == VariableKind::FnMock)) {
      fn_owner_scope = mod_sym->UseTarget()->ScopeDefinedIn;
    }
    else {
      fn_owner_scope = sym->ScopeDefinedIn == mod_scope ? mod_scope : nullptr;
    }
  }

  // A value of a named function's own type is that function,
  // so calling it is calling the function - resolved like
  // the name, overloads and generics included, not through
  // a pointer. Todo: Tidy up.
  if (fn_owner_type == nullptr and fn_owner_scope == nullptr) {
    const auto lhs_ref = const_cast<ExpressionAst&>(lhs).InferTypeRef(sm, meta);
    if (auto [value_fn_name, value_fn_scope] = fn_values::GetFnValueName(lhs_ref);
      value_fn_name != nullptr) {
      fn_name = std::move(value_fn_name);
      fn_owner_scope = value_fn_scope;
    }
  }

  return {fn_owner_type, fn_owner_scope, fn_name};
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::CallSiteOf(
  ExpressionAst &written, ScopeManager &sm,
  CompilerMetaData &meta) -> CallSite {
  // Build an empty call site and attach the written
  // expression into it.
  auto site = CallSite();
  site.Written = &written;

  // Get the owning type (nullptr for free functions), the
  // function scope, and its name, based on the written
  // expression.
  tie(site.OwnerType, site.OwnerScope, site.FnName) = GetFnOwnerTypeAndFnName(written, sm, meta);

  // If we are dealing with a "." or "::" in the left-side
  // of the method, keep a "."'s member access and receiver
  // (a method call), and set the "CalledOn" to a "::"'s
  // explicit type, otherwise the "."'s inferred type.
  if (const auto postfix = written.To<PostfixExpressionAst>(); postfix != nullptr) {
    const auto member_access = postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>();
    if (member_access != nullptr and site.OwnerType != nullptr and site.FnName != nullptr) {
      site.MemberAccess = member_access;
      site.Receiver = &postfix->Operand();
    }
    site.CalledOn = site.IsMethod() ? site.OwnerType.get() : postfix->Operand().To<TypeAst>();
  }
  return site;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::InjectReceiver(
  PostfixExpressionOperatorFunctionCallAst const &fn_call,
  CallSite const &site, CompilerMetaData const &meta) -> void {
  // If a mapped forwarding method has been created, then
  // this is what becomes the "receiver", as the method is
  // on that target type (the View for example). Only
  // "IsMethod" calls reach here, so the site has a receiver.
  const auto fwd_receiver = site.MemberAccess != nullptr ? site.MemberAccess->GetFwdReceiver(meta) : nullptr;
  const auto self_expr = fwd_receiver != nullptr
    ? fwd_receiver
    : site.Receiver;

  // Wrap the "self" expression into a positional argument
  // and inject it into the 0th argument slot. This argument
  // group now has an "injected receiver", which is the one every
  // later reader takes ("regions::PlaceOf", the memory checks,
  // code generation).
  auto receiver = AstClone(self_expr);
  auto self_arg = MakeUnique<FunctionCallArgumentPositionalAst>(nullptr, nullptr, std::move(receiver));
  auto &args = fn_call.Passed(meta).Args;
  args.insert(args.begin(), std::move(self_arg));
}

auto spp::analyse::utils::overload_resolution::_IndirectPrototypes() -> Map<TypeId, Unique<FunctionPrototypeAst>>& {
  static auto protos = spp::utils::PerCompile<Map<TypeId, Unique<FunctionPrototypeAst>>>();
  return *protos;
}

auto spp::analyse::utils::overload_resolution::CreateIndirectPrototype(
  TypeAst const &expr_ty, Scope const &scope)
  -> Unique<FunctionPrototypeAst> {
  // Extract the parameter and return types from the
  // expression type. A type that carries neither is not one
  // a call can be built from (like an alias that was never
  // resolved, say) and the caller reports it as having no
  // valid signatures rather than crashing on it. As alias
  // analysis improves, this can be removed.
  const auto gn_args = expr_ty.LastTypePart()->GnArgGroup.get();
  const auto out_arg = gn_args != nullptr ? gn_args->At("Out") : nullptr;
  const auto args_arg = gn_args != nullptr ? gn_args->At("Args") : nullptr;
  if (out_arg == nullptr or args_arg == nullptr
    or out_arg->IsCompArg() or args_arg->IsCompArg()
    or args_arg->TypeVal->LastTypePart()->GnArgGroup == nullptr) { return nullptr; }

  // One parameter per element; an open tuple's last element is a pack not yet bound ("Tup[Ts]" for a block's or a
  // function's "..Ts"), so its parameter is variadic, as a written "..a: Ts" is, and a call binds the pack.
  auto ret_ty = out_arg->TypeVal;
  const auto elems = args_arg->TypeVal->LastTypePart()->GnArgGroup->GetTypeArgs();
  const auto open = type_compare::IsOpenTuple(TypeRef::Of(*args_arg->TypeVal, scope), scope);
  auto p_tys = Vec<Unique<FunctionParameterAst>>();
  for (auto i = 0uz; i < elems.size(); ++i) {
    if (open and i + 1 == elems.size()) {
      p_tys.emplace_back(MakeUnique<FunctionParameterVariadicAst>(nullptr, nullptr, elems[i]->TypeVal));
      continue;
    }
    p_tys.emplace_back(MakeUnique<FunctionParameterRequiredAst>(nullptr, elems[i]->TypeVal));
  }

  // Create a function prototype based off of the parameter
  // and return type.
  // Todo: When might it be a coroutine, not a subroutine?
  // Todo: Do we set "cmp" here for the subroutine ever?
  auto dummy_param_group = MakeUnique<FunctionParameterGroupAst>(
    nullptr, std::move(p_tys), nullptr);
  auto dummy_name = MakeUnique<IdentifierAst>(
    0uz, "<anonymous>");
  auto dummy_overload = MakeUnique<SubroutinePrototypeAst>(
    SPP_NO_ANNOTATIONS, nullptr, nullptr, std::move(dummy_name),
    nullptr, std::move(dummy_param_group), std::move(ret_ty), nullptr);

  // Return the function prototype.
  return dummy_overload;
}

auto spp::analyse::utils::overload_resolution::IndirectPrototypeOf(
  TypeAst const &fn_type,
  Scope const &scope)
  -> FunctionPrototypeAst* {
  const auto id = TypeRef::Of(fn_type, scope).Id;
  if (id == nullptr) { return nullptr; }
  auto &protos = _IndirectPrototypes();
  if (const auto hit = protos.find(id); hit != protos.end()) { return hit->second.get(); }
  auto proto = CreateIndirectPrototype(fn_type, scope);
  auto *const out = proto.get();
  if (out != nullptr) { protos.emplace(id, std::move(proto)); }
  return out;
}

auto spp::analyse::utils::overload_resolution::RetrieveAllOverloads(
  CallSite &site, ScopeManager &sm,
  CompilerMetaData &meta) -> OverloadCandidates {
  // For named functions (ie non-closures), get all the
  // function overload implementation scopes. Empty list
  // for a value called through its function type.
  auto all_overloads = site.FnName != nullptr and site.OwnerScope != nullptr
    ? GetAllFnScopes(*site.FnName, FromPtr(site.OwnerScope), sm, meta)
    : Vec<FnOverload>{};

  // If the overload list is not empty, ie the target is
  // a named function, return the overload candidates.
  if (not all_overloads.empty()) {
    return OverloadCandidates{
      .IndirectFnType = nullptr,
      .Overloads = std::move(all_overloads)
    };
  }

  // If there are no scopes, the callee is a value called
  // through its function type (a closure, a "Fun*" field
  // or parameter, a constrained generic).
  auto indirect = fn_values::IndirectFnTypeOf(*site.Written, sm, meta);

  // A class extending a function type is no such value: it has the
  // method itself, so calling it is calling that on it.
  if (indirect != nullptr and fn_values::IsFunctor(site.Written->InferTypeRef(sm, meta), *sm.CurrentScope)) {
    site.OwnerType = site.Written->InferType(sm, meta);
    site.OwnerScope = sm.CurrentScope->FindTypeSymbol(FromPtr(site.OwnerType.get()))->LinkedScope;
    site.FnName = MakeShared<IdentifierAst>(
      site.Written->PosStart(), fn_values::CallMethodOf(fn_values::CallConvOf(*indirect, *sm.CurrentScope)));
    site.CalledOn = site.OwnerType.get();
    site.MemberAccess = nullptr;
    site.Receiver = site.Written;
    return OverloadCandidates{nullptr, GetAllFnScopes(*site.FnName, FromPtr(site.OwnerScope), sm, meta)};
  }

  if (const auto proto = indirect != nullptr ? IndirectPrototypeOf(*indirect, *sm.CurrentScope) : nullptr;
    proto != nullptr) {
    all_overloads.emplace_back(overload_resolution::FnOverload{.FnScope = sm.CurrentScope, .Proto = proto});
    return OverloadCandidates{std::move(indirect), std::move(all_overloads)};
  }

  // Otherwise, there are no scopes (handled in caller).
  return OverloadCandidates{nullptr, {}};
}

auto spp::analyse::utils::overload_resolution::BoundGnsOf(
  Scope const &scope)
  -> scopes::GenericSubst {
  // Innermost first for one parameter ("Scope::BoundGns"), so its first binding is the one kept; one binding a
  // parameter to itself binds nothing.
  auto out = scopes::GenericSubst();
  for (auto const &gn : scope.BoundGns()) {
    if (gn.ParamId == 0 or out.Has(gn.ParamId)) { continue; }
    const auto self = gn.Value.IsType() ? scopes::GnId(scopes::ParamTypeId(gn.ParamId)) : scopes::ParamCompId(gn.ParamId);
    if (gn.Value != self) { out.Bind(gn.ParamId, gn.Value); }
  }
  return out;
}

auto spp::analyse::utils::overload_resolution::ReceiverGns(
  Opt<Scope const&> fn_scope, Opt<TypeAst const&> receiver,
  ScopeManager const &sm) -> GenericSubst {
  if (not receiver.has_value() or not fn_scope.has_value()) { return {}; }

  // A method is lowered into its own "sup $f ext FunXxx"
  // block, inside the one it was written in; the generics
  // are on that.
  const auto sup_scope = sup_blocks::EnclosingSupBlock(*fn_scope);
  if (sup_scope == nullptr) { return {}; }
  const auto receiver_type = receiver->WithConvention(nullptr);

  // An instantiated block binds some of its generics already, and only a class that agrees with them is its
  // receiver: "D" extending "Base[Str]" and "Base[Bool]" reaches the "Base[Bool]" block only through "Base[Bool]",
  // though "Base[Str]" matches its pattern "Base[B]" first. By identity, the pattern keys a bound generic as its
  // value, so the match itself asks for agreement, and binds only what the block leaves unbound ("Rest" of a tuple
  // block, whose pack is not bound on attach). What the block binds is passed on as it binds it ("BoundGnsOf", the
  // layer given after this one).
  const auto pattern_id = sup_scope->HeadTypeId();
  if (pattern_id == nullptr) { return {}; }
  auto const *const params = sup_blocks::GnParamsOf(*sup_scope);
  if (params == nullptr) { Ice(*sup_scope->AstNode, *sup_scope, "sup block has no generic parameter group"); }
  // The receiver itself, then the classes it extends, each keyed where it resolves ("UnifyInHierarchy").
  const auto receiver_id = sm.CurrentScope->TypeIdOf(*receiver_type);
  auto inferred = scopes::GenericSubst();
  if (receiver_id == nullptr or not type_members::UnifyInHierarchy(
    receiver_id, *sm.CurrentScope, pattern_id, *sup_scope, inferred, false, false)) { return {}; }

  // A parameter the instance binds is no variable of its pattern, so whatever the match bound it to is dropped: the
  // pattern names it by its value, which is another scope's parameter, never one of the block's own, except in the
  // block's own body, where "P[b, a]" in "P[a, b]"'s instance holds the block's own "b" and "a", and the match would
  // read those back as the block's parameters, binding each to itself and undoing the swap "BoundGnsOf" passes on.
  auto out = scopes::BindingsFor(inferred, *params);
  BoundGnsOf(*sup_scope).Any([&out](const std::uint64_t pid, scopes::GnId) { out.Erase(pid); return false; });
  return out;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::CallSelf(
  FnOverload const &candidate, CallSite const &site,
  ScopeManager const &sm) -> Shared<TypeAst> {
  // The default choice is the type that the function was
  // called on, or the forward type for a forwarded candidate
  // (whose method runs on the forwarded to value). Get its
  // type symbol.
  const auto receiver = candidate.FwdType != nullptr
    ? candidate.FwdType.get()
    : site.CalledOn;
  if (receiver == nullptr) { return nullptr; }

  // Get the symbol, and return the fully qualified name
  // on it. Todo: Will this ever be nullptr?
  const auto receiver_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(receiver));
  auto self_type = AstCloneShared(receiver_sym != nullptr
    ? receiver_sym->FqName()
    : receiver->WithConvention(nullptr));
  self_type->ClearPartsSourceWritten();
  return self_type;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::PinSelfToReceiver(
  Scope const &fn_scope,
  Shared<TypeAst> const &call_self, generic_inference::GenericSolver &solver,
  ScopeManager const &sm) -> void {
  using type_compare::TypeEq;

  // Get the "Self" type from the scope that the function
  // is defined in.
  const auto declared_self = fn_scope.FindEnclosingSelfType();
  if (call_self == nullptr or declared_self == nullptr) { return; }

  // Any function called on a type other than the one that
  // declared it is pinned, whatever it reads "Self" through:
  // a "self" parameter, its signature, or only its body (an
  // associated function calling "Self::f()"). Pinned, it is
  // compiled per receiver, so what it calls through "Self"
  // is the receiver's (an override, an implementation of an
  // abstract method) and not the declaring class's.
  const auto receiver_sym = sm.CurrentScope->FindHeadSymbol(*call_self);
  if (receiver_sym == nullptr or TypeEq(
    TypeRef::Of(*declared_self, fn_scope), TypeRef::Of(*call_self, *sm.CurrentScope), fn_scope,
    *sm.CurrentScope)) { return; }
  const auto concrete = not call_self->IsSelfType() and not receiver_sym->IsGn();
  solver.PinSelf(AstCloneShared(call_self), concrete);
}

auto spp::analyse::utils::overload_resolution::BindSlots(
  PostfixExpressionOperatorFunctionCallAst const &fn_call, FunctionPrototypeAst const &fn_proto,
  Opt<GenericSubst> const &bindings, Scope const &callee_scope,
  ScopeManager &sm, CompilerMetaData &meta) -> Vec<ParamSlot> {
  auto const &fn_args = fn_call.Passed(meta);
  auto const &fn_params = *fn_proto.FnParamGroup;

  // Get the argument names from the provided keyword arguments,
  // and then extract the parameter names too. Check there are
  // no invalidly named keyword arguments.
  const auto a_names = fn_args.GetKeywordArgs()
    | genex::views::transform([](auto *x) { return x->Name.get(); })
    | genex::to<Vec>();

  // The parameters as they were declared: one written "Void" is no
  // longer among the others ("RemoveVoidParams"), but it still has
  // its place, for the "Void" argument given there.
  const auto params = fn_params.GetDeclaredParams();
  const auto is_void_param = [&](FunctionParameterAst const *param) {
    return FunctionParameterGroupAst::IsVoidParam(*param, callee_scope);
  };
  const auto all_p_names = params
    | genex::views::transform([](auto *x) { return x->ExtractName(); })
    | genex::to<Vec>();

  EnforceFnArgNamesKnown(all_p_names, a_names, fn_params);

  // Each argument, keyed by the parameter it is for: a keyword
  // one by the parameter it names, and the positional ones by
  // the parameters no keyword names, in order.
  const auto param_named = [&params](IdentifierAst const &name) -> FunctionParameterAst const* {
    const auto p = genex::find_if(params, [&](auto x) { return *x->ExtractName() == name; });
    return p != params.end() ? *p : nullptr;
  };

  // The positionally matching parameters are the parameter
  // that no argument names.
  auto positional = params
    | genex::views::filter([&](auto p) {
      return genex::none_of(a_names, [&](auto n) { return *p->ExtractName() == *n; });
    })
    | genex::to<Vec>();

  const auto make_slot = [](
    FunctionParameterAst const *param, Shared<IdentifierAst> name,
    Vec<std::size_t> args, const bool is_pack) {
    auto slot = ParamSlot{};
    slot.Param = param;
    slot.Name = std::move(name);
    slot.Args = std::move(args);
    slot.IsPack = is_pack;
    return slot;
  };

  auto taken = Vec<ParamSlot>();
  auto const *keyword_before = static_cast<FunctionCallArgumentAst const*>(nullptr);
  for (auto const &[i, arg] : fn_args.Args | genex::views::enumerate) {

    // Take the keyword arguments by their name and matching
    // parameter. Index stored for LLVM.
    if (auto const *const kw_arg = arg->To<FunctionCallArgumentKeywordAst>(); kw_arg != nullptr) {
      taken.emplace_back(make_slot(param_named(*kw_arg->Name), kw_arg->Name, {i}, false));
      keyword_before = arg.get();
      continue;
    }

    // A "Void" parameter only takes a "Void" argument, and can be
    // left out: any other argument is for the parameter after it.
    while (not positional.empty() and is_void_param(positional.front())
      and not FunctionCallArgumentGroupAst::IsVoidArg(*arg, sm, meta)) { positional |= genex::actions::pop_front; }

    // Otherwise, take the first available parameter for a
    // positional argument, and pop it from the list. One after
    // a keyword is only the variadic parameter's tail ("f(a=1,
    // ..xs)"). One left with no parameter is "Void", no argument,
    // so has no slot (it is still evaluated, "ElaborateCall"), or
    // is one too many.
    if (positional.empty()) {
      RaiseIf<errors::SppFunctionCallTooManyArgumentsError>(
        not FunctionCallArgumentGroupAst::IsVoidArg(*arg, sm, meta),
        ERR_ARGS(fn_proto, fn_params.Params.size(), fn_call, fn_args.Args.size()));
      continue;
    }
    const auto param = positional.front();
    RaiseIf<errors::SppOrderInvalidError>(
      keyword_before != nullptr and param->To<FunctionParameterVariadicAst>() == nullptr,
      ERR_ARGS(Str("kKeywordArg"), *keyword_before, Str("kPositionalArg"), *arg));
    auto name = MakeShared<IdentifierAst>(arg->PosStart(), param->ExtractName()->NameId());
    positional |= genex::actions::pop_front;

    // If this is the last parameter left to match positional
    // arguments, but it is a variadic parameter, swallow the
    // rest of the arguments in a tuple.
    if (positional.empty() and fn_params.GetVariadicParam() != nullptr) {
      auto rest = Vec<std::size_t>();
      for (auto j = i; j < fn_args.Args.size(); ++j) { rest.emplace_back(j); }
      taken.emplace_back(make_slot(param, std::move(name), std::move(rest), true));
      break;
    }

    // Otherwise just store the positionally mapped argument.
    taken.emplace_back(make_slot(param, std::move(name), {i}, false));
  }

  auto slots = Vec<ParamSlot>();
  for (const auto param : params) {
    const auto param_name = param->ExtractName();
    const auto given = genex::find_if(taken, [&](auto const &slot) { return slot.Param == param; });
    if (given != taken.end()) {
      slots.emplace_back(std::move(*given));
      continue;
    }
    if (param->To<FunctionParameterVariadicAst>() != nullptr) {
      slots.emplace_back(make_slot(param, param_name, {}, true));
      continue;
    }

    const auto optional_param = param->To<FunctionParameterOptionalAst>();
    if (is_void_param(param)) { continue; }
    if (optional_param == nullptr or optional_param->DefaultVal == nullptr) { continue; }
    // Each call analyses its own copy of what was written: a clone of
    // the declaration's analysed one shares what it maps to (a forwarded
    // read, "x[i]"), so every caller would share one "GenOnce" frame.
    auto default_val = default_values::AnalyseDefault(
      *optional_param->DefaultVal, optional_param->Type.Get(), callee_scope, sm, meta, bindings);
    slots.emplace_back(make_slot(param, param_name, {}, false));
    slots.back().Default = std::move(default_val);
  }

  // Type each slot as what it is given: the argument (with its convention, or the receiver's type for an injected
  // "self"), the default, or for a pack the list of its elements' types, conventions stripped: its convention is
  // its parameter's ("..xs: &Ts" binds "Ts" to "Str, S32"), and each element's own is checked against it once the
  // instantiation has a parameter per element ("SplitPackSlot"). An open spread last (a template forwarding its
  // own pack, "x, ..b" with "b: Tup[Ts]") gives its tuple's elements after them ("A, Ts"), and leaves it open.
  for (auto &slot : slots) {
    if (slot.Default != nullptr) { slot.Type = slot.Default->InferType(sm, meta); }
    else if (slot.IsPack) {
      slot.Pack.Open = not slot.Args.empty() and fn_args.Args[slot.Args.back()]->IsSpread();
      auto *const open = slot.Pack.Open ? fn_args.Args[slot.Args.back()]->Val.get() : nullptr;
      const auto closed = slot.Args.size() - (open != nullptr ? 1uz : 0uz);
      slot.Pack.Elems.clear();
      for (auto k = 0uz; k < closed; ++k) {
        TupleLiteralAst::AppendElementTypes(slot.Pack.Elems, *fn_args.Args[slot.Args[k]]->Val, sm, meta, true);
      }
      if (open != nullptr) {
        for (auto const *const arg : open->InferType(sm, meta)->LastTypePart()->GnArgGroup->GetTypeArgs()) {
          slot.Pack.Elems.emplace_back(AstCloneShared(arg->TypeVal->WithoutConvention()));
        }
      }
    }
    else { slot.Type = fn_args.Args[slot.Args[0]]->InferType(sm, meta); }
  }
  return slots;
}

auto spp::analyse::utils::overload_resolution::SplitPackSlot(
  Vec<ParamSlot> &slots, FunctionPrototypeAst const &instance,
  FunctionCallArgumentGroupAst const &fn_args, ScopeManager &sm, CompilerMetaData &meta) -> void {
  if (instance.FnParamGroup->GetVariadicParam() != nullptr) { return; }
  const auto pack = genex::find_if(slots, [](auto const &slot) { return slot.IsPack; });
  if (pack == slots.end()) { return; }

  auto const &pack_name = *pack->Param->ExtractName();
  auto elements = Vec<ParamSlot>();
  for (auto const &[i, arg] : pack->Args | genex::views::enumerate) {
    // The slot keeps the template's parameter: what it declares (a generic, "..xs: T") is what ranks the
    // argument ("MatchRank::Bound"), and the instantiation's parameters are matched by name and position.
    auto slot = ParamSlot{};
    slot.Param = pack->Param;
    slot.Name = MakeShared<IdentifierAst>(fn_args.Args[arg]->PosStart(), packs::PackElementNameId(pack_name, i));
    slot.Args = {arg};
    slot.Type = fn_args.Args[arg]->InferType(sm, meta);
    elements.emplace_back(std::move(slot));
  }
  const auto index = pack - slots.begin();
  slots.erase(pack);
  slots.insert(slots.begin() + index, std::make_move_iterator(elements.begin()), std::make_move_iterator(elements.end()));
}

auto spp::analyse::utils::overload_resolution::SlotSite(
  ParamSlot const &slot,
  FunctionCallArgumentGroupAst const &fn_args)
  -> Ast const& {
  if (slot.Default != nullptr) { return *slot.Default; }
  return slot.Args.empty() ? static_cast<Ast const&>(*slot.Name) : *fn_args.Args[slot.Args[0]];
}

auto spp::analyse::utils::overload_resolution::InferAllGns(
  FunctionPrototypeAst const &fn_proto,
  FunctionCallArgumentGroupAst const &fn_args,
  Vec<ParamSlot> const &slots,
  Ast const &owner,
  generic_inference::GenericSolver &solver,
  ScopeManager &sm)
  -> void {
  for (auto const *param : fn_proto.FnParamGroup->GetNonSelfParams()) {
    const auto slot = genex::find_if(slots, [param](auto const &s) { return s.Param == param; });
    if (slot == slots.end()) { continue; }

    // A default infers only what it closes ("alloc: A = GlobalAlloc()"). One still naming the callee's own generics
    // ("y: Vec[T] = Vec[T]::new()") can only restate them, so it is made after solving instead ("CheckCandidate").
    if (slot->Default != nullptr and not type_predicates::IsTypeConcrete(*slot->Type, *sm.CurrentScope)) {
      continue;
    }
    if (not slot->IsPack) {
      solver.Unify(TypeAst::WithSourceSpanAt(slot->Type, SlotSite(*slot, fn_args)), param->Type.Get());
      continue;
    }

    // A pack's elements are matched against what its parameter declares each to be, without the convention,
    // which it declares for all of them. Over a type pack ("..xs: Ts"), their list against "Ts", which binds it.
    // A pack of one element type ("..xs: T") offers each element to it; the open tail of a forwarded pack restates
    // the caller's pack, which binds nothing here.
    const auto element = AstCloneShared(param->Type.Get()->WithoutConvention());
    if (param->As<FunctionParameterVariadicAst>()->OverTypePack) {
      auto site = slot->Pack.Elems.empty()
        ? nullptr
        : TypeAst::WithSourceSpanAt(slot->Pack.Elems[0], SlotSite(*slot, fn_args));
      solver.UnifyPack(slot->Pack.Elems, element, std::move(site));
      continue;
    }
    for (auto const &elem : slot->Pack.Elems) {
      if (packs::DoesTypeNameAnUnboundPack(*elem, *sm.CurrentScope)) { continue; }
      solver.Unify(TypeAst::WithSourceSpanAt(elem, SlotSite(*slot, fn_args)), element);
    }
  }

  solver.Solve(owner);
}

auto spp::analyse::utils::overload_resolution::CheckArgNamesAgainstParams(
  FunctionParameterGroupAst const &func_params,
  Vec<Shared<IdentifierAst>> const &func_param_names,
  Vec<Shared<IdentifierAst>> const &func_param_names_req,
  Vec<IdentifierAst*> const &func_arg_names,
  PostfixExpressionOperatorFunctionCallAst const &fn_call)
  -> void {
  using errors::SppArgumentMissingError;

  EnforceFnArgNamesKnown(func_param_names, func_arg_names, func_params);

  const auto missing_params = func_param_names_req
    | genex::views::not_in(func_arg_names, genex::meta::deref, genex::meta::deref)
    | genex::to<Vec>();
  RaiseIf<SppArgumentMissingError>(
    not missing_params.empty(),
    ERR_ARGS(*missing_params[0], "parameter", fn_call, "argument"));
}

auto spp::analyse::utils::overload_resolution::ValidateArgsMatchParams(
  PostfixExpressionOperatorFunctionCallAst const &fn_call,
  FunctionPrototypeAst const &fn_proto,
  Scope const &fn_scope,
  FunctionCallArgumentGroupAst const &fn_args,
  Vec<ParamSlot> &slots,
  TypeId self_id,
  Scope const &template_scope,
  Vec<std::uint64_t> const &inferred,
  CallSite const &site,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> void {
  using errors::SppTypeMismatchError;

  // A value of type "Void" is no value, and a parameter of that type no parameter, so both drop out of the match:
  // the parameters are read through that view, never edited ("RemoveVoidParams" is the prototype's own to do).
  const auto func_params = fn_proto.FnParamGroup.get();
  const auto params = func_params->GetAllParams()
    | genex::views::filter([&fn_scope](auto const *p) {
      return not FunctionParameterGroupAst::IsVoidParam(*p, fn_scope);
    })
    | genex::to<Vec>();
  // A pack is a list, never "Void" itself (an element that is, is dropped from its instantiation's parameters).
  // A borrowed "self" ("&self" of "Void") is a pointer, as any borrow of a "Void" is ("IsVoidParam"); its argument
  // takes that convention only when the call is elaborated, so it is read off the parameter.
  const auto slot_is_void = [&](ParamSlot const &slot) {
    if (slot.IsPack) { return false; }
    if (slot.Param != nullptr and not FunctionParameterGroupAst::IsVoidParam(*slot.Param, fn_scope)
      and slot.Param->To<FunctionParameterSelfAst>() != nullptr) { return false; }
    if (slot.Default == nullptr) {
      return FunctionCallArgumentGroupAst::IsVoidArg(*fn_args.Args[slot.Args[0]], sm, meta);
    }
    return slot.Type->GetConvention() == nullptr and type_predicates::IsTypeVoid(
      TypeRef::Of(*slot.Type, *sm.CurrentScope), *sm.CurrentScope);
  };
  auto given = Vec<ParamSlot*>();
  for (auto &slot : slots) {
    if (not slot_is_void(slot)) { given.emplace_back(&slot); }
  }

  // "self" is required too: a runtime call injects it, but "Type::method()" has to pass it, or there is no receiver.
  const auto func_param_names = params
    | genex::views::transform([](auto const *x) { return x->ExtractName(); })
    | genex::to<Vec>();
  const auto func_param_names_req = params
    | genex::views::filter([](auto const *x) {
      return x->template To<FunctionParameterRequiredAst>() != nullptr
        or x->template To<FunctionParameterSelfAst>() != nullptr;
    })
    | genex::views::transform([](auto const *x) { return x->ExtractName(); })
    | genex::to<Vec>();
  const auto func_arg_names = given
    | genex::views::transform([](auto const *slot) { return slot->Name.get(); })
    | genex::to<Vec>();
  CheckArgNamesAgainstParams(
    *func_params, func_param_names, func_param_names_req, func_arg_names, fn_call);

  // An argument whose template parameter names a generic inferred from the arguments chose that parameter's type,
  // rather than being held to it ("MatchRank::Bound").
  const auto chose_its_type = [&](ParamSlot const &slot) {
    if (slot.Param == nullptr or inferred.empty()) { return false; }
    const auto declared = template_scope.TypeIdOf(*slot.Param->Type.Get());
    if (declared == nullptr) { return false; }
    return scopes::ParamsNamedBy(declared).Any([&](const std::uint64_t pid) { return genex::contains(inferred, pid); });
  };

  // The slots are in parameter order, and every parameter left has one, so the two line up.
  for (auto [slot, param] : genex::views::zip(given, params)) {
    // A "self" parameter carries no type check of its own: the receiver is what chose this overload to begin with,
    // so there is nothing left to compare it against. It only needs the convention the prototype declares.
    if (const auto self_param = param->To<FunctionParameterSelfAst>(); self_param != nullptr) {
      // Except in the static form ("CheckStaticReceiver").
      if (not site.IsMethod()) { CheckStaticReceiver(*self_param, *fn_args.Args[slot->Args[0]], site, sm, meta); }
      slot->IsSelf = true;
      slot->SelfConv = AstClone(self_param->Conv);
      continue;
    }

    // An instantiation's parameter is its type by identity, looked
    // up as it is rather than read through the instantiation's own
    // bindings, and shown as spelled; so is one written naming
    // "Self", keyed where it is declared. "Self" in it is what the
    // call decided ("PassedOverload::SelfId"): the owning type when
    // the method was reached by forwarding, since "&Str" calling
    // "StrView::eq" must be handed a "StrView", not a "Str" read
    // through "StrView"'s "{ptr, length}" shape (the "Str == Str"
    // bug). One nothing pins, and a variadic parameter's tuple, are
    // read from the parameter as written.
    const auto is_variadic = param->To<FunctionParameterVariadicAst>() != nullptr;
    auto p_sig = is_variadic ? nullptr : self_type::TypeIdWithSelf(param->Type, fn_scope, self_id);
    if (p_sig != nullptr and p_sig->HasSelf) { p_sig = nullptr; }

    // One with no identity can hold a value this very call is working out:
    // that value depends on itself.
    RaiseIf<errors::SppCompTimeConstantError>(
      p_sig == nullptr and fn_scope.PartialTypeIdOf(*param->Type.Get())->HasUnevaluated,
      ERR_ARGS(*param->Type.Written, Vec<Ast const*>{&fn_call}));

    // The parameter's type as shown, built only where one is wanted: an error, and a variadic parameter's tuple. A
    // variadic parameter's element type is read as written, with "Self" what the call decided.
    const auto spelled = [&]() -> Shared<TypeAst> {
      if (p_sig != nullptr) {
        if (auto shown = sm.CurrentScope->TypeAstOf(p_sig); shown != nullptr) { return shown; }
      }
      else if (is_variadic) {
        const auto element = self_type::TypeIdWithSelf(param->Type, fn_scope, self_id);
        if (auto shown = element != nullptr ? sm.CurrentScope->TypeAstOf(element) : nullptr; shown != nullptr) {
          return shown;
        }
      }
      return fn_scope.FindTypeSymbol(FromPtr(param->Type.Get().get()))->FqName()->WithConvention(
        AstClone(param->Type.Get()->GetConvention()));
    };
    // A pack still a parameter here is a template's own forwarded on, open ("SplitPackSlot" gave every closed one a
    // slot per element): used whole, it is the open tuple of its list.
    auto a_type = slot->Type;
    if (slot->IsPack) {
      a_type = asts::generate::common_types::TupleType(SlotSite(*slot, fn_args).PosStart(), Vec(slot->Pack.Elems));
      a_type->Analyse(sm, meta);
    }

    // "..a: T" takes a tuple of "T"s, one per element the call passed; "..a: Ts" (a variadic generic) the tuple of
    // its list, "Tup[Ts]", keyed where "Ts" is bound. Anything else is matched as written.
    auto p_written = Shared<TypeAst const>(param->Type.Get());
    if (const auto variadic_param = param->To<FunctionParameterVariadicAst>(); variadic_param != nullptr) {
      if (variadic_param->OverTypePack) {
        auto p_tuple = asts::generate::common_types::TupleType(
          param->PosStart(), {AstCloneShared(param->Type.Get()->WithoutConvention())});
        p_sig = fn_scope.TypeIdOf(*p_tuple);
        p_written = std::move(p_tuple);
      }
      else {
        auto ts = Vec(slot->Pack.Elems.size(), spelled());
        auto p_tuple = asts::generate::common_types::TupleType(param->PosStart(), std::move(ts));
        p_tuple->Analyse(sm, meta);
        p_written = std::move(p_tuple);
      }
    }
    // The parameter's and the argument's types as resolved, each worked out once, and only if something below asks
    // for it.
    auto p_ref_once = Opt<TypeRef>();
    const auto p_ref = [&]() -> TypeRef const& {
      if (not p_ref_once.has_value()) {
        p_ref_once = p_sig != nullptr ? TypeRef::Of(p_sig, fn_scope) : TypeRef::Of(*p_written, fn_scope);
      }
      return *p_ref_once;
    };
    auto a_ref_once = Opt<TypeRef>();
    const auto a_ref = [&]() -> TypeRef const& {
      if (not a_ref_once.has_value()) { a_ref_once = TypeRef::Of(*a_type, *sm.CurrentScope); }
      return *a_ref_once;
    };

    // A value handed over through its forwarding type is the forwarded-to value, so the argument becomes that
    // call once this overload is chosen.
    const auto forwards = [&] {
      return type_compare::TypeFwdEq(a_ref(), p_ref(), *sm.CurrentScope, fn_scope)
        and marker_sups::CanForward(a_ref(), *sm.CurrentScope);
    };

    // An argument satisfies its parameter either outright, or by binding a generic the call is free to choose.
    const auto conventions_agree = type_compare::ConventionEq(*p_written, *a_type);
    if (not conventions_agree
      or not type_compare::Assignable(p_ref(), a_ref(), fn_scope, *sm.CurrentScope)) {
      // The argument is the given side, the parameter the pattern whose generics it binds, by identity. A
      // parameter whose generic is already fixed by a scope enclosing the caller keys as what it is fixed to, so
      // it has to match exactly.
      const auto a_id = sm.CurrentScope->TypeIdOf(*a_type);
      const auto p_id = p_sig != nullptr ? p_sig : fn_scope.TypeIdOf(*p_written);
      auto inferred = scopes::GenericSubst();
      const auto binds_to_match = conventions_agree and a_id != nullptr
        and p_id != nullptr and scopes::UnifyTypeIds(a_id, p_id, *sm.CurrentScope, fn_scope, inferred);

      // Forwarding is the last resort, tried only once the argument has failed to match any other way - so it
      // never displaces a match by binding that would have bound the parameter's generics correctly.
      if (not binds_to_match and forwards()) {
        slot->IsForwarded = true;
        slot->Rank = MatchRank::Forwarded;
        continue;
      }
      slot->Rank = MatchRank::Bound;
      if (not binds_to_match) {
        // Held here: "ERR_ARGS" keeps references.
        const auto shown = is_variadic ? p_written : spelled();
        Raise<SppTypeMismatchError>(ERR_ARGS(*param, *shown, SlotSite(*slot, fn_args), *a_type));
      }
      continue;
    }

    // The types matched, and may still have matched by forwarding ("&Vec[T]" satisfying a "&View[T]" parameter).
    // This is the argument-position counterpart of a method being called on the value its receiver forwards to.
    // An argument a match by binding accepted never reaches here; "Self" picking the owner when the receiver only
    // forwards to it (above) is what keeps "Str == Str" from reading a "&Str" as a "StrView". Trying the forward
    // before the match by binding instead segfaults a third of the suite.
    slot->IsForwarded = forwards();
    slot->Rank = slot->IsForwarded
      ? MatchRank::Forwarded
      : chose_its_type(*slot)
      ? MatchRank::Bound
      : type_compare::TypeEq(p_ref(), a_ref(), fn_scope, *sm.CurrentScope)
      ? MatchRank::Exact
      : MatchRank::Widened;
  }
}

auto spp::analyse::utils::overload_resolution::NarrowByReturnType(
  Vec<PassedOverload> &pass_overloads,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> void {
  // Nothing to narrow between with fewer than two.
  if (meta.ReturnTypeOverloadResolverType == nullptr or pass_overloads.size() < 2) { return; }

  // Which return the type asked for; the overloads are only moved once it is known that exactly one does.
  auto return_matches = Vec<std::size_t>();
  for (auto i = 0uz; i < pass_overloads.size(); ++i) {
    auto const &matched = pass_overloads[i];
    // Its return type by identity, "Self" what the call decided.
    auto const &proto = *matched.Proto;
    const auto ret_id = scopes::SubstituteSelfId(proto.ReturnType.IdIn(*matched.FnScope), matched.SelfId);
    const auto ret_ref = TypeRef::Of(ret_id, *matched.FnScope);
    if (type_compare::Assignable(
      ret_ref, *meta.ReturnTypeOverloadResolverType, *matched.FnScope, *sm.CurrentScope)) {
      return_matches.emplace_back(i);
    }
  }

  if (return_matches.size() == 1) {
    auto narrowed = Vec<PassedOverload>();
    narrowed.emplace_back(std::move(pass_overloads[return_matches[0]]));
    pass_overloads = std::move(narrowed);
  }
}

auto spp::analyse::utils::overload_resolution::ArityLooseness(
  FunctionPrototypeAst const &proto)
  -> std::uint8_t {
  auto const *const tmpl = proto.Template();
  auto const *const variadic = tmpl->FnParamGroup->GetVariadicParam();
  if (variadic == nullptr) { return 0; }
  auto const *const pack = tmpl->GnParamGroup->GetVariadicParam();
  const auto element = shared_cast<TypeIdentifierAst>(variadic->Type.Get());
  const auto pack_name = pack != nullptr ? shared_cast<TypeIdentifierAst>(pack->Name) : nullptr;
  return element != nullptr and pack_name != nullptr and *element == *pack_name ? 2 : 1;
}

auto spp::analyse::utils::overload_resolution::BestRanked(
  Vec<RankedOverload> const &overloads) -> Vec<std::size_t> {
  const auto beats = [](RankedOverload const &a, RankedOverload const &b) {
    auto better = false;
    for (auto const &[rank_a, rank_b] : genex::views::zip(a.Ranks, b.Ranks)) {
      if (rank_a > rank_b) { return false; }
      better |= rank_a < rank_b;
    }
    if (better) { return true; }
    const auto loose_a = ArityLooseness(*a.Proto);
    const auto loose_b = ArityLooseness(*b.Proto);
    if (loose_a != loose_b) { return loose_a < loose_b; }
    return fn_signatures::IsWithin(*a.Proto, a.Params, *b.Proto, b.Params)
      and not fn_signatures::IsWithin(*b.Proto, b.Params, *a.Proto, a.Params);
  };

  auto best = Vec<std::size_t>();
  for (auto i = 0uz; i < overloads.size(); ++i) {
    const auto beaten = genex::any_of(overloads, [&](auto const &other) {
      return &other != &overloads[i] and beats(other, overloads[i]);
    });
    if (not beaten) { best.emplace_back(i); }
  }
  return best;
}

auto spp::analyse::utils::overload_resolution::RaiseAmbiguous(
  const asts::Site use, const StrView what, Vec<FunctionPrototypeAst const*> const &protos,
  const StrView attempted) -> void {
  using namespace std::string_literals;
  auto signatures = Str();
  for (auto const *proto : protos) { signatures += "\n    - "s + proto->PrintSignature(""); }
  Raise<errors::SppFunctionCallOverloadAmbiguousError>(ERR_ARGS(use, what, StrView(signatures), attempted));
}

auto spp::analyse::utils::overload_resolution::SelectBestRanked(
  Vec<PassedOverload> &pass_overloads,
  const std::size_t arg_count)
  -> void {
  if (pass_overloads.size() < 2) { return; }
  const auto ranked_of = [arg_count](PassedOverload const &o) {
    auto ranked = RankedOverload{
      o.Proto, Vec<MatchRank>(arg_count, MatchRank::Unbound), Vec<FunctionParameterAst const*>(arg_count, nullptr)};
    for (auto const &slot : o.Slots) {
      for (const auto i : slot.Args) {
        ranked.Ranks[i] = slot.Rank;
        if (not slot.IsSelf) { ranked.Params[i] = slot.Param; }
      }
    }
    return ranked;
  };
  auto best = Vec<PassedOverload>();
  for (const auto i : BestRanked(pass_overloads | genex::views::transform(ranked_of) | genex::to<Vec>())) {
    best.emplace_back(std::move(pass_overloads[i]));
  }
  pass_overloads = std::move(best);
}

auto spp::analyse::utils::overload_resolution::ManageMatchedOverloads(
  PostfixExpressionOperatorFunctionCallAst const &fn_call,
  Vec<PassedOverload> const &pass_overloads,
  Vec<FailedOverload> const &fail_overloads,
  FunctionCallArgumentGroupAst const &arg_group,
  const bool has_receiver,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> void {
  // How the call's arguments read, for either error below; a method's receiver as "Self".
  using namespace std::string_literals;
  const auto arg_usage_signature = [&arg_group, has_receiver, &sm, &meta] {
    return arg_group.Args
      | genex::views::enumerate
      | genex::views::transform([has_receiver, &sm, &meta](auto const &x) {
        auto const &[i, arg] = x;
        return i == 0 and has_receiver ? "Self"_str : arg->InferType(sm, meta)->ToString();
      })
      | genex::views::intersperse(", "_str)
      | genex::views::join
      | genex::to<Str>();
  };

  // If there are no pass overloads, raise an error.
  if (pass_overloads.empty()) {
    auto failed_signatures_and_errors = "\n" + (fail_overloads
      | genex::views::transform([](auto const &f) {
        return "    - "s + f.Proto->PrintSignature("") + ": "s + f.Reason;
      })
      | genex::views::intersperse("\n"_str)
      | genex::views::join
      | genex::to<Str>());

    auto sub_errors = fail_overloads
      | genex::views::transform([](auto const &f) { return Str(f.Error->what()); })
      | genex::to<Vec>();

    Raise<errors::SppFunctionCallNoValidSignaturesError>(
      ERR_ARGS(fn_call, failed_signatures_and_errors, arg_usage_signature()),
      std::move(sub_errors));
  }

  // If there are multiple pass overloads, raise an error.
  if (pass_overloads.size() > 1) {
    const auto protos = pass_overloads
      | genex::views::transform([](auto const &x) -> FunctionPrototypeAst const* { return x.Proto; })
      | genex::to<Vec>();
    RaiseAmbiguous(fn_call, "function call", protos, arg_usage_signature());
  }
}

auto spp::analyse::utils::overload_resolution::ReceiversPack(
  FunctionPrototypeAst const &fn_proto, Scope const &fn_scope, Opt<scopes::GenericSubst> const &bindings)
  -> Opt<Vec<TypeId>> {
  auto const *const param = fn_proto.FnParamGroup->GetVariadicParam();
  if (param == nullptr or not param->OverTypePack) { return Nullopt; }
  const auto pack = SubstituteTypeId(
    fn_scope.TypeIdOf(*param->Type.Get()->WithoutConvention()), bindings.value_or(scopes::GenericSubst()));
  if (pack == nullptr or not scopes::IsPackTypeId(pack)) { return Nullopt; }
  auto elems = Vec(scopes::HeaderOf(pack).PackElements);
  const auto is_open = genex::any_of(elems, [&](const TypeId elem) {
    const auto spelled = fn_scope.TypeAstOf(elem);
    return spelled == nullptr or packs::DoesTypeNameAnUnboundPack(*spelled, fn_scope);
  });
  return is_open ? Nullopt : Opt<Vec<TypeId>>(std::move(elems));
}

auto spp::analyse::utils::overload_resolution::CheckCandidate(
  PostfixExpressionOperatorFunctionCallAst const &fn_call,
  FnOverload &candidate, CallSite const &site, const bool is_indirect,
  ScopeManager &sm, CompilerMetaData &meta) -> PassedOverload {
  using errors::SppFunctionCallTooManyArgumentsError;
  auto fn_proto = candidate.Proto;
  auto fn_scope = candidate.FnScope;
  const auto is_variadic_fn = fn_proto->FnParamGroup->GetVariadicParam() != nullptr;
  auto const &fn_args = fn_call.Passed(meta);

  // An open spread ("..b", a pack of unknown length) is only ever
  // taken whole by a variadic parameter, as the last positional
  // argument, once every fixed positional parameter has its own:
  // landing on a fixed parameter would give it a whole pack. The
  // call it is in stands for every length past the fixed
  // parameters ("_ResolveOpenSpread"), which only a variadic
  // candidate accepts.
  const auto spread = genex::find_if(fn_args.Args, [](auto const &arg) { return arg->IsSpread(); });
  if (spread != fn_args.Args.end()) {
    const auto is_positional = [](auto const &arg) {
      return arg->template To<FunctionCallArgumentPositionalAst>() != nullptr;
    };
    const auto spread_at = static_cast<std::size_t>(spread - fn_args.Args.begin());
    const auto positional_before = static_cast<std::size_t>(genex::count_if(
      fn_args.Args.begin(), spread, is_positional));
    const auto named = fn_args.GetKeywordArgs();
    const auto fixed_positional = static_cast<std::size_t>(genex::count_if(
      fn_proto->FnParamGroup->GetAllParams(), [&](auto const *param) {
        return param->template To<FunctionParameterVariadicAst>() == nullptr
          and genex::none_of(named, [&](auto const *kw) { return *kw->Name == *param->ExtractName(); });
      }));
    const auto after = genex::find_if(
      fn_args.Args.begin() + static_cast<std::ptrdiff_t>(spread_at) + 1, fn_args.Args.end(), is_positional);
    RaiseIf<SppFunctionCallTooManyArgumentsError>(
      not is_variadic_fn or positional_before < fixed_positional,
      ERR_ARGS(*fn_proto, fn_proto->FnParamGroup->Params.size(), fn_call, fn_args.Args.size()));

    // The call's own mistake, not the candidate's: raised as it is (D7).
    RaiseIf<errors::SppSpreadNotLastError>(after != fn_args.Args.end(), ERR_ARGS(**spread, **after));
  }

  // Add a generic solver for the function generics. The order
  // of precedence is that the call wrote explicitly, then the
  // "sup" enclosed generics on the receiver, then the pre-bound
  // scope generics. So for "SomeType[A=S32]()::func[B=Str]",
  // "A=S32" is a receiver arg, "B=Str" is a explicit arg, and
  // any generic symbols in scope are the pre-bound ones.
  auto solver = generic_inference::GenericSolver(*fn_proto->GnParamGroup, *fn_scope, sm, meta);
  solver.Give(std::move(generic_inference::NamedGnArgs(
    *fn_call.GnArgGroup, *fn_proto->GnParamGroup, FromPtr(fn_scope), *fn_proto->Name, sm, meta)->Args));
  solver.Give(
    ReceiverGns(FromPtr(fn_scope), FromPtr(candidate.FwdType != nullptr ? candidate.FwdType.get() : site.OwnerType.get()), sm));
  if (candidate.ReachedThrough != nullptr) { solver.Give(BoundGnsOf(*candidate.ReachedThrough)); }

  // Determine the true value for "Self" for this function
  // call, and then pin that self into the receiver. A value
  // called through its function type ("h.f()", "f" a field)
  // is not pinned: its prototype is built from that type,
  // so it is declared by no class and is not instantiated
  // per receiver.
  const auto call_self = CallSelf(candidate, site, sm);
  if (not is_indirect) { PinSelfToReceiver(*fn_scope, call_self, solver, sm); }

  // Get the solver's currently known bindings. A default is
  // read with what is known so far, "Self" as the call
  // pinned it. Bind the slots, and infer all the generics
  // from the solver.
  const auto default_bindings = solver.KnownBindings();
  auto slots = BindSlots(fn_call, *fn_proto, default_bindings, const_cast<Scope&>(*fn_scope), sm, meta);
  InferAllGns(*fn_proto, fn_args, slots, *site.Written, solver, sm);
  const auto inferred = solver.InferredParams();
  auto const &template_scope = *fn_scope;

  // What the variadic parameter actually receives: the list of
  // the trailing arguments' types, each as written nowhere.
  auto given_pack = Opt<packs::GivenPack>();
  if (is_variadic_fn) {
    const auto variadic_param = fn_proto->FnParamGroup->GetVariadicParam();
    const auto pack = genex::find_if(slots, [&](auto const &slot) { return slot.Param == variadic_param; });
    if (pack != slots.end()) {
      given_pack = packs::GivenPack{.Open = pack->Pack.Open};
      for (auto const &elem : pack->Pack.Elems) {
        auto copy = AstCloneShared(elem);
        copy->ClearPartsSourceWritten();
        given_pack->Elems.emplace_back(std::move(copy));
      }

      // One the receiver binds already is its list: the arguments are then checked against that, as against any
      // parameters.
      if (const auto known = ReceiversPack(*fn_proto, *fn_scope, default_bindings); known.has_value()) {
        RaiseIf<SppFunctionCallTooManyArgumentsError>(
          given_pack->Open or given_pack->Elems.size() > known->size(),
          ERR_ARGS(*fn_proto, fn_proto->FnParamGroup->Params.size() - 1 + known->size(), fn_call, fn_args.Args.size()));
        RaiseIf<errors::SppArgumentMissingError>(
          given_pack->Elems.size() < known->size(),
          ERR_ARGS(*variadic_param->ExtractName(), "parameter", fn_call, "argument"));
        given_pack->Elems = *known
          | genex::views::transform([&](const TypeId elem) { return AstCloneShared(sm.CurrentScope->TypeAstOf(elem)); })
          | genex::to<Vec>();
      }
    }
  }

  // Found or made from the solution's identity: no arguments
  // are built. A value called through its function type is no
  // function to make per pack: its pack is the type's own
  // ("FunMut[Tup[Ts], R]"), bound by the inference above.
  auto template_proto = fn_proto;
  tie(fn_proto, fn_scope) = monomorphization::FindOrMakeFnInstance(
    *fn_proto, *fn_scope, solver.SolvedArgsId(), given_pack.has_value() and not is_indirect ? Opt<packs::GivenPack const&>(*given_pack) : Nullopt,
    sm, meta);
  candidate.Proto = fn_proto;
  candidate.FnScope = fn_scope;
  SplitPackSlot(slots, *fn_proto, fn_args, sm, meta);

  // A default the call takes is made again once everything is solved. The one "BindSlots" made (and inference
  // read) had only what was bound before inference; the instantiation's own parameter carries it translated with
  // the whole solution ("Vec[T]::new()" as the default of an "A" inferred from a later argument).
  // The instantiation's parameters are the template's less any now "Void", so its own is found by name, the
  // identity a keyword argument gives it.
  if (fn_proto != template_proto) {
    for (auto &slot : slots) {
      if (slot.Default == nullptr) { continue; }
      const auto param = genex::find_if(fn_proto->FnParamGroup->Params, [&](auto const &p) {
        return p->ExtractName()->NameId() == slot.Name->NameId();
      });
      if (param == fn_proto->FnParamGroup->Params.end()) { continue; }
      auto const *const optional = (*param)->To<FunctionParameterOptionalAst>();
      if (optional == nullptr or optional->DefaultVal == nullptr) { continue; }
      // Written in the instantiation's terms ("FindOrMakeFnInstance").
      slot.Default = default_values::AnalyseDefault(
        *optional->DefaultVal, optional->Type.Get(), *fn_scope, sm, meta);
      slot.Type = slot.Default->InferType(sm, meta);
    }
  }

  // What "Self" stands for at this call ("PassedOverload::SelfId"): what the call decided ("CallSelf"), else the
  // owner, read from the instantiation's own scope, where the owner's generics are bound.
  auto self_id = call_self != nullptr ? sm.CurrentScope->TypeIdOf(*call_self) : nullptr;
  if (self_id == nullptr and fn_scope != nullptr) {
    if (const auto owner = fn_scope->FindEnclosingSelfType(); owner != nullptr) {
      self_id = fn_scope->TypeIdOf(*owner);
    }
  }

  ValidateArgsMatchParams(
    fn_call, *fn_proto, *fn_scope, fn_args, slots, self_id, template_scope, inferred, site, sm, meta);
  return PassedOverload{fn_scope, fn_proto, std::move(slots), self_id};
}

auto spp::analyse::utils::overload_resolution::FindMisfitSlot(
  MethodEntry const &entry, Vec<ParamSlot> const &slots, Scope const &scope) -> ParamSlot const* {
  const auto misfit = genex::find_if(slots, [&](ParamSlot const &slot) {
    if (slot.IsPack or slot.Default != nullptr or slot.Type == nullptr or slot.Param == nullptr) { return false; }
    if (slot.Param->To<FunctionParameterSelfAst>() != nullptr) { return false; }
    const auto declared_id = entry.FnScope->TypeIdOf(*slot.Param->Type.Get());
    if (declared_id == nullptr) { return false; }

    // A parameter naming generics takes what matches its shape, whatever
    // binds them (their constraints are the solve's to report); a concrete
    // one what is assignable to it.
    if (scopes::DoesTypeIdNameAnyGnParams(declared_id)) {
      const auto given_id = scope.TypeIdOf(*slot.Type);
      return given_id != nullptr
        and not generic_inference::MatchGiven(given_id, scope, declared_id, *entry.FnScope, false).first;
    }
    return not type_compare::Assignable(
      slot.Param->Type.In(*entry.FnScope), TypeRef::Of(*slot.Type, scope), *entry.FnScope, scope);
  });
  return misfit != slots.end() ? &*misfit : nullptr;
}

auto spp::analyse::utils::overload_resolution::InferTemplateReceiver(
  PostfixExpressionOperatorFunctionCallAst const &fn_call, TypeAst const &receiver, IdentifierAst const &fn_name,
  ScopeManager &sm, CompilerMetaData &meta)
  -> Shared<TypeAst> {
  // The class the receiver names, through a "use"; a "type" alias is not looked through (its parameters are not its
  // target's).
  auto const &scope = *sm.CurrentScope;
  auto *const named = member_lookup::FindTypeSymbolOrError(scope, receiver);
  auto *const cls = named != nullptr ? named->UseTarget() : nullptr;
  if (cls == nullptr or cls->Alias != nullptr or cls->LinkedScope == nullptr) { return nullptr; }

  // Every block written over the class, conditional ones included (a bare template only has its unconditional ones
  // attached). A copy, as instantiating while solving can file more blocks in the map. A blanket block ("sup [T] T")
  // says nothing about the receiver's arguments, so it is not one.
  const auto blocks = sm.Tree().SupBlocksOf(*TypeRef::ForKindCheck(*cls->LinkedScope).Template());
  if (blocks.empty()) { return nullptr; }

  // Each block's method of this name is solved against the analysed arguments, like a free function over the block's
  // parameters (a method inherits them, so its own solve binds them), without instantiating anything. A candidate the
  // arguments do not fit, or whose constraints they fail, is dropped, as a call's overload is. What is left gives its
  // block's pattern, solved: the receiver.
  auto fits = Vec<TypeId>();
  auto tried = 0uz;
  auto misfit = Opt<Tup<FunctionParameterAst const&, FunctionCallArgumentAst const&, Shared<TypeAst>>>();
  for (auto const *const block : blocks) {
    auto const *const params = sup_blocks::GnParamsOf(*block);
    const auto pattern = block->HeadTypeId();
    if (params == nullptr or pattern == nullptr) { continue; }
    const auto declared = scopes::ParamsDeclaredBy(*params);
    // Todo: a method the block inherits through its "ext" ("Vec::from_iter" through "FromIterator[T]") is not one of
    //  its own, so is not reached (docs_open/generic-inference-sites.md I2.8).
    for (auto const &entry : MethodsOf(*block, fn_name)) {
      ++tried;
      entry.Proto->QuerySignature(fn_call, sm, meta);
      entry.Proto->QueryDefaults(fn_call, sm, meta);
      auto slots = Vec<ParamSlot>();
      const auto self = [&]() -> TypeId {
        try {
          auto const &proto = *entry.Proto;
          auto solver = generic_inference::GenericSolver(*proto.GnParamGroup, *entry.FnScope, sm, meta);
          solver.Give(std::move(generic_inference::NamedGnArgs(
            *fn_call.GnArgGroup, *proto.GnParamGroup, FromPtr(entry.FnScope), *proto.Name, sm, meta)->Args));
          slots = BindSlots(fn_call, proto, solver.KnownBindings(), *entry.FnScope, sm, meta);

          // "self" given as an argument ("W::get(&w)") is a value of the block's pattern, which no other parameter
          // names: it binds the block's generics as a method call's receiver does ("ReceiverGns").
          if (auto const *const self_param = proto.FnParamGroup->GetSelfParam(); self_param != nullptr) {
            const auto self_slot = genex::find_if(slots, [&](auto const &slot) { return slot.Param == self_param; });
            if (self_slot != slots.end() and not self_slot->Args.empty()) {
              const auto self_type = fn_call.Passed(meta).Args[self_slot->Args[0]]->Val->InferType(sm, meta);
              solver.Give(ReceiverGns(FromPtr(entry.FnScope), FromPtr(self_type->WithoutConvention().get()), sm));
            }
          }
          InferAllGns(proto, fn_call.Passed(meta), slots, *fn_call.Lhs(), solver, sm);
          const auto solved = solver.SolvedArgsId();
          if (solved == nullptr) { return nullptr; }

          // The receiver may name the enclosing function's own generics ("Vec[U]" inside "fun f[U](x: U)", whose
          // body is analysed with "U" open), but not one of the block's, which the solve left unbound.
          const auto solved_self = scopes::SubstituteTypeId(pattern, scopes::BindingsOfArgs(solved, declared));
          if (solved_self == nullptr) { return nullptr; }
          if (scopes::ParamsNamedBy(solved_self).Any([&](const std::uint64_t id) { return declared.Has(id); })) {
            return nullptr;
          }

          // An argument its parameter cannot take rules the block out ("x: S32" given "true", "k: Key[A]" given a
          // "Res"). The full check is the chosen overload's, once the receiver is written. "self" is read as "Self",
          // the pattern with the block's parameters open, and was checked against the receiver as the slots were
          // bound ("BindSlots").
          return FindMisfitSlot(entry, slots, scope) == nullptr ? solved_self : nullptr;
        }
        catch (errors::SemanticError const &e) {
          if (not RejectionReasonOf(e).has_value()) { throw; }
          return nullptr;
        }
      }();

      // A fit is a receiver; a block ruled out by an argument keeps the first
      // such argument, to report if it was the only candidate.
      if (self != nullptr) {
        if (not genex::contains(fits, self)) { fits.emplace_back(self); }
      }
      else if (auto const *const slot = FindMisfitSlot(entry, slots, scope); slot != nullptr and not misfit) {
        misfit.emplace(*slot->Param, *fn_call.Passed(meta).Args[slot->Args[0]], slot->Type);
      }
    }
  }

  // With one candidate, an argument it cannot take is why nothing was
  // inferred: that mismatch is the error, as it is with the receiver written.
  if (fits.empty() and tried == 1 and misfit.has_value()) {
    auto const &[param, arg, arg_type] = *misfit;
    Raise<errors::SppTypeMismatchError>(ERR_ARGS(param, *param.Type.Get(), arg, *arg_type));
  }
  if (fits.empty()) { return nullptr; }
  RaiseIf<errors::SppStaticCallReceiverAmbiguousError>(
    fits.size() > 1,
    ERR_ARGS(receiver, ErrTypeAt(TypeRef::Of(fits[0], scope), receiver, scope),
      ErrTypeAt(TypeRef::Of(fits.size() > 1 ? fits[1] : fits[0], scope), receiver, scope)));
  return scope.TypeAstOf(fits[0]);
}

template <typename E>
auto spp::analyse::utils::overload_resolution::IsError(
  errors::SemanticError const &error)
  -> bool {
  return dynamic_cast<E const*>(&error) != nullptr;
}

auto spp::analyse::utils::overload_resolution::RejectionReasonOf(
  errors::SemanticError const &error)
  -> Opt<StrView> {
  using namespace errors;
  if (IsError<SppFunctionCallAbstractFunctionError>(error)) { return "calling an abstract function"; }
  if (IsError<SppFunctionCallTooManyArgumentsError>(error)) { return "too many arguments"; }
  if (IsError<SppArgumentNameInvalidError>(error)) { return "invalid argument name"; }
  if (IsError<SppArgumentMissingError>(error)) { return "missing required argument"; }
  if (IsError<SppTypeMismatchError>(error)) { return "type mismatch"; }
  if (IsError<SppGenericParameterConflictError>(error)) { return "inferred generic parameter conflict"; }
  if (IsError<SppGenericParameterNotInferredError>(error)) { return "generic parameter not inferred"; }
  if (IsError<SppGenericArgumentTooManyError>(error)) { return "too many generic arguments"; }
  if (IsError<SppGenericConstraintError>(error)) { return "generic constraint not satisfied"; }
  return Nullopt;
}

auto spp::analyse::utils::overload_resolution::AgreedType(
  Vec<FnOverload> const &candidates,
  FuncRef<TypeAst const*(std::size_t, FnOverload const&)> type_of) -> Shared<TypeRef> {
  auto expected = Shared<TypeRef>(nullptr);
  auto expected_scope = static_cast<Scope const*>(nullptr);
  for (auto const &[c, candidate] : candidates | genex::views::enumerate) {
    auto const *const type = type_of(c, candidate);
    if (type == nullptr or not type_predicates::IsTypeConcrete(*type, *candidate.FnScope)) { return nullptr; }
    const auto ref = MakeShared<TypeRef>(TypeRef::Of(*type, *candidate.FnScope));
    if (expected != nullptr and not type_compare::TypeEq(*expected, *ref, *expected_scope, *candidate.FnScope)) {
      return nullptr;
    }
    expected = ref;
    expected_scope = candidate.FnScope;
  }
  return expected;
}

auto spp::analyse::utils::overload_resolution::CheckStaticReceiver(
  FunctionParameterSelfAst const &self_param, FunctionCallArgumentAst const &arg, CallSite const &site,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using errors::SppTypeMismatchError;
  auto const *const receiver = site.CalledOn;
  if (receiver == nullptr or receiver->IsSelfType()) { return; }
  const auto receiver_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(receiver));
  auto const *const a_sym = arg.Val->InferTypeRef(sm, meta).Symbol;
  if (receiver_sym == nullptr or a_sym == nullptr or receiver_sym->IsGn() or a_sym->IsGn()) { return; }
  const auto receiver_tmpl = TypeRef::ForKindCheck(*receiver_sym, *sm.CurrentScope).Template();
  if (type_predicates::IsOrExtendsTemplate(*a_sym, *sm.CurrentScope, *receiver_tmpl)) { return; }

  // Named only for the error, and held here: "ERR_ARGS" keeps references, not the copy.
  const auto a_type = arg.Val->InferType(sm, meta)->WithoutConvention();
  Raise<SppTypeMismatchError>(ERR_ARGS(self_param, *receiver, arg, *a_type));
}

SPP_MOD_BEGIN
spp::analyse::utils::overload_resolution::OverloadSolver::OverloadSolver(
  PostfixExpressionOperatorFunctionCallAst &fn_call,
  ExpressionAst &callee, ScopeManager &sm,
  CompilerMetaData &meta) :
  _Call(fn_call),
  _Sm(&sm),
  _Meta(&meta),
  _Site(CallSiteOf(callee, sm, meta)),
  _Candidates(RetrieveAllOverloads(_Site, sm, meta)) {
  // Before anything reads their parameters, a bad one being its own error and
  // not the call's.
  for (auto const &candidate : _Candidates.Overloads) { candidate.Proto->QuerySignature(fn_call, sm, meta); }
}

spp::analyse::utils::overload_resolution::OverloadSolver::~OverloadSolver() = default;

auto spp::analyse::utils::overload_resolution::OverloadSolver::ExpectedArgTypes() const -> Vec<Shared<TypeRef>> {
  // One type per argument, where every candidate agrees on it ("AgreedType"), else null.
  auto const &args = _Call.Passed(*_Meta).Args;
  auto out = Vec<Shared<TypeRef>>(args.size());

  // An expansion ("..t") has not been unpacked yet, so argument
  // positions do not yet line up with parameters. Cannot give
  // a list of types yet.
  const auto expands = genex::any_of(args, [](auto const &arg) { return arg->IsSpread(); });
  if (expands or _Candidates.Overloads.empty()) { return out; }

  // Only an argument that is itself a call reads its expected type (to choose among overloads differing by return
  // type, "SPP_RETURN_TYPE_OVERLOAD_HELPER"), or an array or tuple literal (to type its elements).
  const auto reads_type = [](FunctionCallArgumentAst const &arg) {
    return asts::IsFuncCall(*arg.Val) or expr_utils::HasSlottedElements(*arg.Val);
  };
  if (genex::none_of(args, [&](auto const &arg) { return reads_type(*arg); })) { return out; }

  // Each candidate's parameters the written arguments line up with
  // (a method's receiver is not among them).
  auto params = Vec<Vec<FunctionParameterAst*>>();
  for (auto const &candidate : _Candidates.Overloads) {
    params.emplace_back(_Site.IsMethod()
      ? candidate.Proto->FnParamGroup->GetNonSelfParams()
      : candidate.Proto->FnParamGroup->GetAllParams());
  }

  // The parameter an argument lines up with, by position or keyword. No parameter there, a pack, or one naming
  // "Self": what the argument must be is not known without the argument, so a multi-overload call as the argument
  // is ambiguous.
  for (auto const &[i, arg] : args | genex::views::enumerate) {
    if (not reads_type(*arg)) { continue; }
    const auto kw_arg = arg->To<FunctionCallArgumentKeywordAst>();
    out[i] = AgreedType(_Candidates.Overloads, [&](const std::size_t c, FnOverload const &) -> TypeAst const* {
      auto const &ps = params[c];
      const auto found = kw_arg == nullptr
        ? (i < ps.size() ? ps[i] : nullptr)
        : [&]() -> FunctionParameterAst* {
          for (const auto p : ps) { if (*p->ExtractName() == *kw_arg->Name) { return p; } }
          return nullptr;
        }();
      if (found == nullptr or found->To<FunctionParameterVariadicAst>() != nullptr
        or type_predicates::DoesTypeNameSelf(*found->Type.Get())) { return nullptr; }
      return found->Type.Get().get();
    });
  }
  return out;
}

auto spp::analyse::utils::overload_resolution::OverloadSolver::ExpectedCompArgTypes() const -> Vec<Shared<TypeRef>> {
  // As "ExpectedArgTypes", for the comp arguments: each candidate's
  // parameter's own type ("cmp n: T" has none, nor does a pack,
  // whose type is its elements').
  auto const &args = _Call.GnArgGroup->Args;
  auto out = Vec<Shared<TypeRef>>(args.size());
  if (_Candidates.Overloads.empty() or args.empty()) { return out; }

  auto bound = Vec<Vec<GenericParameterAst*>>();
  for (auto const &candidate : _Candidates.Overloads) {
    bound.emplace_back(type_resolution::ParamsBoundByArgs(args, candidate.Proto->GnParamGroup->Params));
  }
  for (auto i = 0uz; i < args.size(); ++i) {
    if (not args[i]->IsCompArg()) { continue; }
    out[i] = AgreedType(_Candidates.Overloads, [&](const std::size_t c, FnOverload const &) -> TypeAst const* {
      auto *const param = bound[c][i];
      if (param == nullptr or param->IsVariadic()) { return nullptr; }
      param->QueryHeader(_Call, *_Sm, *_Meta);
      return param->CompType.Get().get();
    });
  }
  return out;
}

auto spp::analyse::utils::overload_resolution::OverloadSolver::Resolve() -> Pair<PassedOverload, Shared<TypeAst const>> {
  auto const &fn_call = _Call;
  const auto sm = _Sm;
  const auto meta = _Meta;
  auto const &site = _Site;
  auto &candidates = _Candidates;

  // A method called on a value takes that value as "self":
  // "1.add(2)" is checked as "S32::add(1, 2)". A runtime
  // access naming no method (a closure held in an field)
  // is called as the value it is, with no receiver.
  const auto has_receiver = site.IsMethod() and candidates.IndirectFnType == nullptr;
  if (has_receiver) { InjectReceiver(fn_call, site, *meta); }
  auto pass_overloads = Vec<PassedOverload>{};
  auto fail_overloads = Vec<FailedOverload>{};

  // Before any is judged, as their signatures were: a bad default is not the
  // call's error, to be listed as why a candidate does not fit.
  for (auto const &candidate : candidates.Overloads) { candidate.Proto->QueryDefaults(fn_call, *sm, *meta); }

  // Check each provided overload for a complete match.
  // Save the "passed" overloads, and reject the failed
  // ones (store for potential error).
  for (auto &candidate : candidates.Overloads) {
    auto checked = _Check(candidate);
    if (checked.has_value()) { pass_overloads.emplace_back(std::move(*checked)); }
    else { fail_overloads.emplace_back(std::move(checked.error())); }
  }

  NarrowByReturnType(pass_overloads, *sm, *meta);
  SelectBestRanked(pass_overloads, fn_call.Passed(*meta).Args.size());

  ManageMatchedOverloads(
    fn_call, pass_overloads, fail_overloads,
    fn_call.Passed(*meta), has_receiver, *sm, *meta);

  // Only now is it known which overload the call makes, so only
  // now is its instantiation required; the other candidates' were
  // built just to check the call against.
  pass_overloads[0].Proto->RequireInstance(sm->Tree().Instances, asts::Site(fn_call.Source.OriginalExpr));
  pass_overloads[0].HasReceiver = has_receiver;

  return {std::move(pass_overloads[0]), candidates.IndirectFnType};
}

auto spp::analyse::utils::overload_resolution::OverloadSolver::MaxParams() const -> std::size_t {
  auto most = 0uz;
  for (auto const &candidate : _Candidates.Overloads) {
    auto const &group = *candidate.Proto->FnParamGroup;
    const auto fixed = genex::count_if(group.GetNonSelfParams(), [](auto const *param) {
      return param->template To<FunctionParameterVariadicAst>() == nullptr;
    });
    most = std::max(most, static_cast<std::size_t>(fixed));
  }
  return most;
}

auto spp::analyse::utils::overload_resolution::OverloadSolver::_Check(
  FnOverload &candidate)
  -> Expected<PassedOverload, FailedOverload> {
  // A check that raises part way has its "meta" changes put back
  // by the guards it unwinds through.
  try {
    return CheckCandidate(_Call, candidate, _Site, _Candidates.IndirectFnType != nullptr, *_Sm, *_Meta);
  }
  catch (errors::SemanticError const &e) {
    const auto reason = RejectionReasonOf(e);
    if (not reason.has_value()) { throw; }
    return Unexpected(FailedOverload{candidate.Proto, MakeShared<errors::SemanticError const>(e), Str(*reason)});
  }
}

SPP_MOD_END

auto spp::analyse::utils::overload_resolution::ElaborateCall(
  FunctionCallArgumentGroupAst &args,
  PassedOverload &overload,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> Vec<std::size_t> {
  // The values are moved out of the written arguments into one keyword argument per slot. Nothing analysed is
  // dropped: the scopes an argument's analysis created (a loop's, a closure's) name its value as their "AstNode".
  auto written = std::move(args.Args);
  args.Args.clear();

  // Where each was written, by the first argument it takes; a default, written nowhere, is after them all.
  auto written_at = Vec<std::size_t>();
  for (auto &slot : overload.Slots) {
    written_at.emplace_back(slot.Args.empty() ? written.size() : slot.Args[0]);
    auto conv = Unique<ConventionAst>(nullptr);
    auto val = Unique<ExpressionAst>(nullptr);
    if (slot.Default != nullptr) { val = std::move(slot.Default); }
    else if (slot.IsPack and slot.Args.size() == 1 and written[slot.Args[0]]->IsSpread()) {
      // An open spread taken whole is the pack itself, not a tuple
      // holding it.
      val = std::move(written[slot.Args[0]]->Val);
    }
    else if (slot.IsPack) {
      // Elements and an open spread together ("ParamSlot::Pack",
      // open) are only in a template that is never emitted; the
      // value only has to hold them.
      auto elems = slot.Args
        | genex::views::transform([&](auto i) { return std::move(written[i]->Val); })
        | genex::to<Vec>();
      val = MakeUnique<TupleLiteralAst>(nullptr, std::move(elems), nullptr);
    }
    else {
      auto &arg = *written[slot.Args[0]];
      conv = std::move(arg.Conv);
      val = std::move(arg.Val);
    }

    // "self" takes the prototype's convention, whose tokens are placed on the receiver the call was made through.
    if (slot.IsSelf) {
      conv = std::move(slot.SelfConv);
      if (auto *const m = conv != nullptr ? conv->To<ConventionMutAst>() : nullptr) {
        m->TokBorrow = lex::Token(lex::SppTokenType::TK_BORROW, val->PosStart());
        m->TokMut = lex::Token(lex::SppTokenType::KW_MUT, val->PosStart());
      }
      else if (auto *const r = conv != nullptr ? conv->To<ConventionRefAst>() : nullptr) {
        r->TokBorrow = lex::Token(lex::SppTokenType::TK_BORROW, val->PosStart());
      }
    }

    // A value handed over through its forwarding type becomes the forwarding call.
    if (slot.IsForwarded) {
      val = marker_sups::BuildFwdCall(std::move(val), TypeRef::Of(*slot.Type, *sm.CurrentScope), sm, meta);
    }

    args.Args.emplace_back(
      MakeUnique<FunctionCallArgumentKeywordAst>(slot.Name, std::move(conv), std::move(val)));
  }

  // An argument no slot took is "Void", no argument ("BindSlots"): kept after the slots, as it is still evaluated.
  for (auto const &[i, arg] : written | genex::views::enumerate) {
    if (arg != nullptr and arg->Val != nullptr) {
      written_at.emplace_back(i);
      args.Args.emplace_back(
        MakeUnique<FunctionCallArgumentPositionalAst>(std::move(arg->Conv), nullptr, std::move(arg->Val)));
    }
  }

  auto run_order = Vec<std::size_t>();
  for (auto i = 0uz; i < args.Args.size(); ++i) { run_order.emplace_back(i); }
  genex::actions::sort(run_order, {}, [&](const auto i) { return MakePair(written_at[i], i); });
  return run_order;
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::MethodsDeclaredIn(
  Scope const &block, const spp::utils::InternedId mock) -> Vec<MethodEntry> {
  // Each method is lowered to its own "sup $name ext FunXxx" block, a child scope of the block it was written in.
  auto out = Vec<MethodEntry>();
  for (auto const &child : block.Children) {
    const auto [ext, proto] = fn_values::FnBlockOf(*child);
    if (proto == nullptr or ext->Name->As<TypeIdentifierAst>()->NameId() != mock) { continue; }
    out.emplace_back(MethodEntry{.FnScope = child.get(), .Proto = proto, .ReachedThrough = &block});
  }
  return out;
}

auto spp::analyse::utils::overload_resolution::MethodsOf(
  Scope const &scope, IdentifierAst const &name) -> Vec<MethodEntry> {
  // Create an entry for the scope in the method table. This
  // auto creates the value for this key, which is a
  // "MethodTable". Built-in generation caching is reused.
  auto &table = _MethodTables()[&scope];
  const auto is_type = scope.LinkedTypeSymbol != nullptr;

  // A type reads its methods off all its super scopes, so its entries stand while "GetSupScopes" hands back the same
  // list; a "sup" block reads only its own.
  if (is_type) {
    const auto sups = scope.GetSupScopes();
    if (table.From == nullptr or table.From != sups.Token()) {
      table.From = sups.Token();
      table.Sups = sups;
      table.ByName.clear();
    }
  }
  else if (table.Sups.empty()) {
    table.Sups = {const_cast<Scope*>(&scope)};
  }

  // Intern the function name (an identifier), which is the
  // key of the method table. If found in the cache, pull it
  // out.
  const auto key = static_cast<std::uint32_t>(name.NameId());
  if (const auto hit = table.ByName.find(key); hit != table.ByName.end()) {
    return hit->second;
  }

  // Each "sup $name ext FunXxx" in each "sup" scope, in its
  // own block.
  auto found = Vec<MethodEntry>();
  const auto mock = name.FnMockNameId();
  for (const auto sup_scope : table.Sups) { found.append_range(MethodsDeclaredIn(*sup_scope, mock)); }

  // Overrides: the derived of two with the same signature is
  // kept. Its signature is read in its own block, the other's
  // where it was reached.
  auto hidden = Set<FunctionPrototypeAst const*>();
  for (auto const &derived : found) {
    for (auto const &base : found) {
      // For a override to be an override, the "derived" scope
      // must in-fact be a derived scope in the sup-tree. Also
      // skip for exact by-pointer prototype matches.
      if (derived.Proto == base.Proto
        or scope.DepthDiff(FromPtr(derived.ReachedThrough)) >= scope.DepthDiff(FromPtr(base.ReachedThrough))) { continue; }

      // If the signature matches, then the derived one wins,
      // so mark the base version as "hidden". This will be
      // removed from the available set.
      if (fn_signatures::SameSignature(*derived.Proto, *derived.FnScope, *base.Proto, *base.ReachedThrough)) {
        hidden.insert(base.Proto);
      }
    }
  }

  // Filter off, by ast, any function prototype asts that have
  // been overridden by more derived versions. Add the set into
  // method table for this key.
  found |= genex::actions::remove_if([&hidden](auto const &e) { return hidden.contains(e.Proto); });
  table.ByName[key] = found;
  return found;
}

auto spp::analyse::utils::overload_resolution::RequireMethodOn(
  MethodEntry const &method, TypeSymbol const &receiver,
  ScopeManager &sm, CompilerMetaData &meta) -> FunctionPrototypeAst* {
  auto const &sym = *receiver.AsBound();
  if (sym.LinkedScope == nullptr) { return nullptr; }

  // The receiver's method of the same signature, overrides applied: its own override, else the method as inherited.
  auto const *found = static_cast<MethodEntry const*>(nullptr);
  const auto entries = MethodsOf(*sym.LinkedScope, *method.Proto->Name);
  for (auto const &entry : entries) {
    if (fn_signatures::SameSignature(*entry.Proto, *entry.FnScope, *method.Proto, *method.ReachedThrough)) {
      found = &entry;
      break;
    }
  }
  if (found == nullptr) { return nullptr; }

  // Solved as a call on the receiver with no arguments of its own solves it ("CheckCandidate"): the receiver's sup
  // generics, the block's bound ones, then "Self" pinned to the receiver.
  auto tm = sm.NewManagerAt(FromPtr(sym.LinkedScope));
  const auto receiver_type = AstCloneShared(sym.FqName());
  receiver_type->ClearPartsSourceWritten();
  auto solver = generic_inference::GenericSolver(*found->Proto->GnParamGroup, *found->FnScope, tm, meta);
  solver.Give(ReceiverGns(FromPtr(found->FnScope), FromPtr(receiver_type.get()), tm));
  if (found->ReachedThrough != nullptr) { solver.Give(BoundGnsOf(*found->ReachedThrough)); }
  PinSelfToReceiver(*found->FnScope, receiver_type, solver, tm);

  auto given = Opt<packs::GivenPack>();
  if (const auto pack = ReceiversPack(*found->Proto, *found->FnScope, solver.KnownBindings()); pack.has_value()) {
    given = packs::GivenPack();
    for (const auto elem : *pack) { given->Elems.emplace_back(AstCloneShared(tm.CurrentScope->TypeAstOf(elem))); }
  }
  return monomorphization::RequireFnInstance(
    *found->Proto, *found->FnScope, solver.SolvedArgsId(),
    given.has_value() ? Opt<packs::GivenPack const&>(*given) : Nullopt, tm, meta);
}

/// [CHECKED]
auto spp::analyse::utils::overload_resolution::GetAllFnScopes(
  IdentifierAst const &target_fn_name, Opt<Scope const&> target_scope,
  ScopeManager &sm, CompilerMetaData &meta) -> Vec<FnOverload> {
  // If the name is empty (non-symbolic call) then return
  // "no scopes". If the target scope is nullptr, then the
  // functions are being superimposed over a generic type.
  if (target_fn_name.Val.empty() or not target_scope.has_value()) { return {}; }

  // Check for namespaced (module-level) functions (they
  // will have no inheritable generics as they are free
  // functions, not inside a "sup" block): each "$func" mock
  // block of the module and its ancestors.
  auto overload_scopes = Vec<FnOverload>();
  if (target_scope->LinkedNamespaceSymbol != nullptr) {
    const auto mock = target_fn_name.FnMockNameId();
    for (auto const *const ancestor : target_scope->GetAncestors()) {
      for (auto const &entry : MethodsDeclaredIn(*ancestor, mock)) {
        overload_scopes.emplace_back(FnOverload{.FnScope = entry.FnScope, .Proto = entry.Proto});
      }
    }
  }

  // Functions belonging to a type will have inheritance
  // generics from "sup [...] Type { ... }": its methods,
  // once overrides are applied ("MethodsOf"). Get the
  // available methods from the target scope and add them
  // to the local overload set.
  else {
    for (auto const &entry : MethodsOf(*target_scope, target_fn_name)) {
      overload_scopes.emplace_back(
        FnOverload{.FnScope = entry.FnScope, .Proto = entry.Proto, .ReachedThrough = entry.ReachedThrough});
    }
  }

  // Next, get scopes from "forwarding types" (ie FwdRef and
  // FwdMut return types). Forwarding is a fallback, so the
  // receiver's own methods shadow the forwarded-to ones;
  // without this, a type whose forwarded-to type also forwards
  // (e.g. "NonNull[Str]" -> "&Str" -> "&StrView") sees both
  // "fwd_ref" overloads and the forwarding call is ambiguous.
  if (target_scope->LinkedTypeSymbol != nullptr
    and overload_scopes.empty()) {
    // Get the scopes on the scope for the forwarded type,
    // and append the scope list to the previously discovered
    // ones.
    const auto [fwd_ref_sup, fwd_mut_sup] = marker_sups::FindFwdSups(
      TypeRef::Of(*target_scope->LinkedTypeSymbol, *sm.CurrentScope), *sm.CurrentScope);
    const auto fwd_ref = marker_sups::FwdTargetOf(fwd_ref_sup);
    const auto fwd_mut = marker_sups::FwdTargetOf(fwd_mut_sup);
    if (fwd_ref.Symbol != nullptr or fwd_mut.Symbol != nullptr) {
      // Forwarded to a "dyn" type ("Single[dyn W]" to "&dyn W"), it is "W"'s methods that a call reaches, as on a
      // "dyn W" itself ("GetFnOwnerTypeAndFnName"); the call goes through the forwarded value's vtable.
      const auto fwd = fwd_ref.Symbol != nullptr ? fwd_ref : fwd_mut;
      const auto inner_sym = type_members::MemberOwnerOf(fwd, *sm.CurrentScope);

      auto fwd_overloads = inner_sym != nullptr
        ? GetAllFnScopes(target_fn_name, FromPtr(inner_sym->LinkedScope), sm, meta)
        : Vec<FnOverload>{};

      for (auto &i : fwd_overloads) {
        i.FwdType = AstCloneShared(inner_sym->FqName());
      }
      overload_scopes.append_range(genex::views::move(fwd_overloads));
    }
  }

  // Return all the found function scopes.
  return overload_scopes;
}
