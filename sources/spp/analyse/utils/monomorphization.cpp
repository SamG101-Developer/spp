module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.monomorphization;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.aliases;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_generics;
import spp.analyse.utils.packs;
import spp.analyse.utils.self_type;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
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
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.identifier_ast;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.token_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.visibility;
import spp.utils.ice;
import spp.utils.ptr;
import spp.utils.stats;
import spp.utils.types;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, AliasInfo);
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GnPackParamId);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, ScopeTree);
use_alias(spp::analyse::scopes, ScopeTypeIdentifierName);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeKey);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, AstClone);
use_alias(spp::asts, AstCloneShared);
use_alias(spp::asts, ClassAttributeAst);
use_alias(spp::asts, ClassPrototypeAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionParameterOptionalAst);
use_alias(spp::asts, FunctionParameterRequiredAst);
use_alias(spp::asts, FunctionParameterVariadicAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, GenericArgumentGroupAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, LocalVariableSingleIdentifierAst);
use_alias(spp::asts, SupPrototypeExtensionAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::asts::meta, MetaGuard);

namespace spp::analyse::utils::monomorphization {
  namespace {
    /// What a read makes an instantiation through, while it can ("StartInstantiatingOnRead"): no tree is none.
    struct InstantiatingOnRead {
      spp::analyse::scopes::ScopeTree *Tree = nullptr;
      spp::asts::meta::CompilerStage Stage = spp::asts::meta::CompilerStage::kPreAnalyseSemantics;
    };
  }

  /// The templates waiting, in the order they were recorded.
  static auto _Pending = Vec<FunctionPrototypeAst*>();

  /// The index of the next template to be drained.
  static auto _Cursor = 0uz;

  /// Membership of the unconsumed part of the pending templates.
  static auto _Queued = Set<FunctionPrototypeAst*>();

  static thread_local auto instantiation_depth = 0uz;

  /// [CHECKED]
  /// The limit of the instantiation depth that generics can
  /// cause, for example to stop an infinite vector of vectors
  /// being instantiated recursively.
  static constexpr auto kMaxFnInstantiationDepth = 64uz;

  /// The limit of the nesting of class instantiations being made
  /// at once ("InstantiationDepth").
  static constexpr auto kMaxClsInstantiationDepth = 128uz;

  /// [CHECKED]
  /// The limit of the number of parts/arguments in a generic
  /// instantiation, to prevent infinite tuple expansion from
  /// exhausting compiler memory: a function's or a class's.
  static constexpr auto kMaxInstantiationSize = 256uz;

  static auto _OnRead = InstantiatingOnRead();

  /**
   * Type an instantiation's parameter symbols from its signature, once the signature is substituted. The symbols are
   * copies of the template's, which stage 6 typed (it only ever runs on the template); the signature is what the
   * instantiation is, so each takes its parameter's type from it:
   * - "Self", pinned to a call's receiver, is pinned into the signature first: "self" is the receiver (its symbol
   *   with "self"'s convention), and a parameter written against "Self" ("source: &Self" in an inherited
   *   "clone_from") means it too. Unpinned, the signature keeps "Self" as written (it is substituted per call,
   *   "PassedOverload::SelfId"), so a symbol written against it keeps the class its scope read "Self" as.
   * - A variadic parameter declares one element but binds the tuple the call collected its trailing arguments into.
   * - A parameter bound to a callable keeps the interface its generic's constraint promised ("IndirectFnType"): a
   *   "FunMut" satisfies "FunMov" while also being callable through a borrow, so reading the substituted type would
   *   make this body consume the value here and borrow it in the next instantiation, which ownership checking cannot
   *   account for. The constraint lives on the template's generic parameter, which nothing in the instantiation
   *   refers to any more.
   * A destructuring parameter binds each name to a part of its type, which its scope read already, so is left.
   * @param new_fn_proto The instantiated prototype, whose signature is substituted and pinned in place.
   * @param fn_proto The template, which still carries the generic constraints.
   * @param pinned_self What the instantiation pins "Self" to (a call's receiver), or @c nullptr .
   * @param given_pack What the call gives the variadic parameter, or @c nullptr .
   * @param tm A scope manager positioned at the instantiation's scope.
   * @param meta Associated metadata.
   */
  static auto TypeParamSymbolsFromSignature(
    FunctionPrototypeAst &new_fn_proto, FunctionPrototypeAst const &fn_proto,
    Shared<TypeAst> const &pinned_self,
    Opt<packs::GivenPack const&> given_pack, ScopeManager &tm,
    CompilerMetaData &meta) -> void;

  /**
   * Give a closed pack its elements as parameters (pack-design.md phase 4): "..xs: &Ts" called with "(Str, S32)" is
   * "xs#0: &Str, xs#1: &S32" in the instantiation, each a parameter of its own, with the pack's convention. So codegen
   * emits one parameter per element (a borrow a pointer) and each is a value of its own to the memory checks. The
   * pack's symbol stays, closed, listing them ("PackInfo::Elements"); it holds nothing itself. An open pack (a
   * template forwarding a pack it has not closed) keeps its tuple: its instantiation is never emitted.
   * @param new_fn_proto The instantiated prototype, its signature substituted.
   * @param given_pack What the call gives the variadic parameter, or @c nullptr .
   * @param tm A scope manager positioned at the instantiation's scope.
   * @param meta Associated metadata.
   */
  static auto ExpandClosedPack(
    FunctionPrototypeAst &new_fn_proto, Opt<packs::GivenPack const&> given_pack, ScopeManager &tm,
    CompilerMetaData &meta) -> void;

  /**
   * Whether an instantiation is concrete: every argument it pins names a real type or value, and every type in its
   * own signature resolves to one. A non-concrete instantiation is still a template as far as anything downstream is
   * concerned, so codegen has nothing to emit for it.
   * @param args_id The identity of the arguments this instantiation pins.
   * @param new_fn_proto The instantiated prototype whose signature is checked.
   * @param instance_self What "Self" is in the instantiation, or @c nullptr .
   * @param tm A scope manager positioned at the instantiation's scope.
   * @param meta Associated metadata.
   * @return If the instantiation is fully concrete.
   */
  static auto ComputeIsConcrete(
    const TypeId args_id,
    FunctionPrototypeAst const &new_fn_proto,
    Opt<TypeAst const&> instance_self,
    ScopeManager &tm,
    CompilerMetaData &meta)
    -> bool;

  /**
   * The first step of every instantiation: copy the template's scope, "depth" levels down (a class's alone, a
   * function's with its own scope below the mock block, a "sup" block's with each member's mock block and function
   * scope), and give the copy its own symbols - below it too when "own_below" - so substituting into them leaves the
   * template's alone (the copy constructor's "own_depth"). Nothing below "depth" is copied: a body is analysed afresh where it is
   * instantiated.
   * @param tmpl The template's scope.
   * @param depth How many levels of the template's descendants to copy.
   * @param own_below Whether the copied descendants get their own symbols too, or share the template's.
   * @return The copy, not yet attached to the scope tree.
   */
  static auto CopyTemplateScope(
    Scope const &tmpl,
    const std::size_t depth,
    const bool own_below)
    -> Unique<Scope>;

  /**
   * Record an instantiation's own name in terms that mean the same wherever it is read. A type argument that is
   * closed where it is written - a generic bound to a closed type, or a type naming one ("ControlBlock[T]" with "T"
   * bound to "S32") - records that type, and keeps its spelling: the name is only printed, while every lookup (and
   * expression substitution, which leaves a name recording anything but a parameter alone) follows the recorded
   * identity. One still open stays as written: an open name built from the minting scope's bindings would grow when
   * read again ("Single[Arr[T]]" inside "Single"). A comp argument whose value is closed is written as what it folds
   * to, the comp form of the same record: a comp value has no written identity to stamp, as its identity is its
   * folded spelling ("Scope::CompKey"), and its spelling is what is mangled and printed.
   * @param args The instantiation's own arguments, a copy private to its name.
   * @param scope The scope the instantiation is made from, whose bindings the arguments are read through.
   */
  static auto RecordClosedBindings(
    GenericArgumentGroupAst &args,
    Scope const &scope)
    -> void;

  /**
   * The name an argument of an arguments' identity ("Scope::ArgsIdOf") binds under: its parameter's own name, else
   * one spelled from its identity ("ParamNameOf": "Self", or a variadic pack's), which a parameter's records the
   * identity of, as the parameter's own name does.
   */
  static auto BindingTypeName(
    scopes::TypeIdArg const &arg)
    -> Shared<TypeIdentifierAst>;

  /**
   * "BindingTypeName" for a comp argument.
   */
  static auto BindingCompName(
    scopes::TypeIdArg const &arg)
    -> Shared<IdentifierAst>;

  /// Generate a "type id" from the generic arguments embedded
  /// into the "args_id", with some additional modifications;
  /// the self-referential params like "T=T" are dropped, and
  /// the variadic pack tuple is appended (variadic function
  /// parameters, not generics).
  static auto CallArgsId(
    FunctionPrototypeAst const &fn_proto, const TypeId args_id,
    Opt<packs::GivenPack const&> given_pack,
    Opt<Scope const&> scope) -> TypeId;

  /// Make each instance a constant in "id"'s comp arguments is read through ("Wrap[3_uz]" in
  /// "Other[n=Wrap[3_uz]::m]"), not made yet: until it is, the constant cannot be read, so "id" stays unresolved and
  /// an instance made under it could never be found again.
  static auto MakeConstantOwners(
    const TypeId id, Scope const &scope, ScopeManager &tm, CompilerMetaData &meta) -> void;

  /**
   * Create the symbol that binds a type parameter to "value", the identity of the type given for it, held as that
   * identity holds it (a binding to "&Str" is borrowed).
   * @param name The parameter's name, which the binding is registered under.
   * @param value The identity of the type bound.
   * @param sm The scope manager whose current scope the value is read in.
   * @param meta The compiler meta data.
   * @return The symbol for the binding.
   */
  static auto CreateGnTypeSymbol(
    Shared<TypeIdentifierAst> const &name,
    const TypeId value,
    ScopeManager &sm,
    CompilerMetaData &meta)
    -> Shared<TypeSymbol>;

  /**
   * "CreateGnTypeSymbol" for a comp argument: a variable symbol carrying the bound comp-time value, typed as its
   * parameter is declared ("cmp n: USize"), which the value has been checked against; a pack ("cmp ..ns: USize") is
   * the tuple of that type, one per element its value holds, as a type pack is bound to a tuple. One typed by another
   * ("cmp n: T") is typed as that is bound here, and only by its value while that is open: the value may not be readable
   * yet, as a constant named through a type ("Self::n") is only reachable once the "sup" blocks are attached.
   * @param name The parameter's name, which the binding is registered under.
   * @param value The identity of the value bound.
   * @param scope The instance's scope, its types bound already.
   * @param sm The scope manager whose current scope the value is read in.
   * @param meta The compiler meta data.
   * @param param The parameter's symbol, if the scope declares the parameter.
   * @return The symbol for the binding.
   */
  static auto CreateGnCompSymbol(
    Shared<IdentifierAst> const &name,
    const CompId value,
    Scope const &scope,
    ScopeManager &sm,
    CompilerMetaData &meta,
    Opt<VariableSymbol const&> param)
    -> Shared<VariableSymbol>;

  /**
   * Record which parameter a binding binds: the one the scope declares under its name ("old", the symbol the binding
   * replaces - the parameter itself, or, in a copy of an instantiation as one made through a "use" of a generic
   * class is, a binding of it, which already names the parameter), or else one inherited from an enclosing "sup"
   * block, which was never declared here and is reached through the parents ("inherited", only asked when needed).
   */
  static auto BindParam(
    auto &binding,
    auto old,
    auto &&inherited)
    -> void;

  /**
   * Register a type binding into an instantiation's scope, replacing the template's own (unbound) parameter symbol
   * of the same name. A type parameter's constraints are written on the template, so they are carried over.
   */
  static auto RegisterGnTypeSymbol(
    Scope &scope,
    Shared<TypeSymbol> const &binding)
    -> void;

  /**
   * "RegisterGnTypeSymbol" for a comp binding.
   */
  static auto RegisterGnCompSymbol(
    Scope &scope,
    Shared<VariableSymbol> const &binding)
    -> void;

  /// The shared second step of all instantiation: bind the
  /// generic parameters, against the arguments lists one after
  /// the other: for each generic argument, create a generic
  /// symbol, and register it into the scope. Then for "cls" and
  /// "sup" scopes, add the "Self" symbol.
  static auto BindInstance(
    Scope &scope, Vec<TypeId> const &args_ids,
    Opt<Scope&> self_of, ScopeManager &sm,
    CompilerMetaData &meta) -> void;

  /**
   * Analyse a type a substitution has just produced. These types are reached out of the order the writer's own types
   * are, so the checks that assume that order are relaxed for them: an instantiation may name an abstract type before
   * the implementation that satisfies it is attached, and a "sup" block's super class is as visible from the
   * instantiation as it was from the template. The relaxations only ever loosen what the caller already allows.
   *
   * @param type The substituted type to analyse.
   * @param tm The scope manager to analyse it through.
   * @param meta The compiler meta data.
   * @param ignore_access Whether access modifiers are ignored.
   */
  static auto AnalyseSubstitutedType(
    TypeAst &type,
    ScopeManager &tm,
    CompilerMetaData &meta,
    const bool ignore_access)
    -> void;

  /// "InstantiateForScope"'s making, through "tm" and "meta": the instance "id" names, made (a class's from its
  /// identity, analysing only its arguments; anything else analysed as written there). Null when nothing is made.
  static auto MakeFromId(
    TypeId id, Scope const &scope, ScopeManager &tm, CompilerMetaData &meta) -> TypeSymbol*;

  /// Read the types that the variable symbols on the type
  /// carry (the class's fields as variable symbols -> their
  /// types), through the generic bindings.
  static auto ReadVarSymbolTypes(
    Scope const &scope, ScopeManager &tm, CompilerMetaData &meta,
    Opt<TypeAst const&> self_type, const bool is_cls = false,
    scopes::GenericSubst const &class_args = {}) -> void;

  /// Create the scope of a generic substitution of a function,
  /// bound to the arguments whose identity is "args_id"
  /// ("Scope::ArgsIdOf"); the caller files it against the base
  /// function.
  static auto CreateGnFnScope(
    Scope const &old_fun_scope, const TypeId args_id,
    ScopeManager const &sm, CompilerMetaData &meta)
    -> Unique<Scope>;

  /// How many nodes "id" is as syntax, which spells each
  /// repeated part out again where its interned key shares
  /// it: "(T, T)" doubled "d" times is 2^d leaves, but "d"
  /// keys. Counted on the keys ("memo"), so linear in them;
  /// stops counting at "cap". A comp argument counts its
  /// nodes ("SpelledCompSizeOf").
  static auto SpelledSizeOf(
    const scopes::TypeId id, const std::size_t cap,
    Map<scopes::TypeId, std::size_t> &memo) -> std::size_t;

  /// "SpelledSizeOf" for a comp value: its nodes ("(n, (n, n))"
  /// is 5), and a type a constant is named through by its own
  /// size, so a comp argument that grows is bounded as a type
  /// argument is.
  static auto SpelledCompSizeOf(
    const scopes::CompId id, const std::size_t cap,
    Map<scopes::TypeId, std::size_t> &memo) -> std::size_t;

  /// Compile-time detection of template recursion to prevent a
  /// memory overload within the compiler. For example, "f[T]"
  /// asking for "f[Vec[T]]" or "f[(T, T)]" gets recursively deeper.
  /// Refuse if the recursion gets too deep, or the arguments
  /// get too large.
  static auto EnforceFnInstantiationBounded(
    FunctionPrototypeAst const &tmpl,
    Opt<FunctionPrototypeAst::GenericSubstitution const&> requested_by,
    const TypeId args_id) -> std::size_t;

  /// A generic alias's target under "args_id", spelled and
  /// analysed ("Opt[Str]" is "Var[Some[Str], None]").
  static auto AliasTargetOf(
    TypeSymbol const &alias,
    const TypeId args_id,
    ScopeManager &sm,
    CompilerMetaData &meta) -> Shared<TypeAst>;

  /// The name a class instance is made under, from the name
  /// asking for it ("type_part", whose arguments are stamped with
  /// what they mean where they are written): a closed instance's
  /// arguments are its identity's, each pointing where it was
  /// written; an open one's are recorded in its own terms
  /// ("RecordClosedBindings").
  static auto InstanceNameOf(
    TypeIdentifierAst &type_part,
    const TypeId args_id,
    Scope const &scope) -> Shared<TypeIdentifierAst>;

  /// Attach a class instance's scope to the scope tree: where the
  /// alias was written for an alias's instance, else beside its
  /// template; its symbol only where its name tells it apart.
  static auto AttachInstanceScope(
    Unique<Scope> &&new_cls_scope,
    Shared<TypeSymbol> const &new_cls_sym,
    Shared<AliasInfo> &&new_alias) -> void;

  /// The argument lists a class instance's parameters are bound
  /// to ("BindInstance"): its arguments (a variant's, its members'
  /// list), then for an alias its target's.
  static auto InstanceBoundArgs(
    TypeSymbol const &new_cls_sym,
    const TypeId args_id) -> Vec<TypeId>;
}

auto spp::analyse::utils::monomorphization::TypeParamSymbolsFromSignature(
  FunctionPrototypeAst &new_fn_proto, FunctionPrototypeAst const &fn_proto,
  Shared<TypeAst> const &pinned_self,
  Opt<packs::GivenPack const&> given_pack, ScopeManager &tm,
  CompilerMetaData &meta) -> void {
  auto const *const new_fn_scope = tm.CurrentScope;
  auto const &params_scope = *new_fn_scope->Children[0];
  auto const *const self_param = new_fn_proto.FnParamGroup->GetSelfParam();
  const auto symbol_of = [&](IdentifierAst const &name) { return params_scope.FindVarSymbol(name, true); };

  // "Self" pinned into the signature.
  if (pinned_self != nullptr) {
    for (auto const &param : new_fn_proto.FnParamGroup->Params) {
      if (param.get() == self_param) {
        const auto substituted_self = AstCloneShared(pinned_self);
        substituted_self->Stage7_AnalyseSemantics(tm, meta);
        param->Type.ResolveAs(substituted_self);
        if (auto *const sym = symbol_of(*param->ExtractName()); sym != nullptr) {
          sym->Type = substituted_self->WithConvention(AstClone(self_param->Conv));
        }
      }
      else if (type_predicates::DoesTypeNameSelf(*param->Type.Get())) {
        param->Type.ResolveAs(
          self_type::SubstituteSelf(*param->Type.Get(), FromPtr(pinned_self.get()), *new_fn_scope, tm, meta));
      }
    }
  }

  // Each named parameter's symbol, from its parameter.
  auto const *const variadic_param = new_fn_proto.FnParamGroup->GetVariadicParam();
  for (auto const *p : new_fn_proto.FnParamGroup->GetNonSelfParams()) {
    if (p->Var->To<LocalVariableSingleIdentifierAst>() == nullptr) { continue; }
    auto *const sym = symbol_of(*p->ExtractName());
    if (sym == nullptr) { continue; }
    // The pack, used whole, is the tuple of its list. Closed when the call gave every element; a template
    // forwarding its own pack leaves it open, an open tuple.
    if (p == variadic_param and given_pack.has_value()) {
      auto pack_type = asts::generate::common_types::TupleType(p->PosStart(), Vec(given_pack->Elems));
      pack_type->Stage7_AnalyseSemantics(tm, meta);
      sym->Type = std::move(pack_type);
      if (sym->Pack.has_value()) { sym->Pack->Open = given_pack->Open; }
    }
    else if (not type_predicates::DoesTypeNameSelf(*p->Type.Get())) { sym->Type = p->Type.Get(); }

    // The interface a callable parameter's constraint promised, read as the parameter's own type is: the
    // constraint is written in the template's terms ("FunMov[(T,), U]"), and what the call needs is this
    // instantiation's argument and return types.
    const auto declared = p->Type.Written;
    if (declared == nullptr) { continue; }
    const auto gn_param = genex::find_if(
      fn_proto.GnParamGroup->Params, [&](auto const &g) { return *g->Name == *declared; });
    if (gn_param == fn_proto.GnParamGroup->Params.end() or (*gn_param)->TypeConstraints == nullptr) { continue; }
    for (auto const &c : (*gn_param)->TypeConstraints->Constraints) {
      if (not type_predicates::IsTypeFunction(TypeRef::ForKindCheck(*c, *new_fn_scope), *new_fn_scope)) {
        continue;
      }
      auto fn_type = type_resolution::ReadType(*c, ExprSubst::In(*new_fn_scope));
      fn_type->Stage7_AnalyseSemantics(tm, meta);

      // Through an alias, as the name of what it resolves to
      // ("TypeRef" never answers with an alias).
      const auto head = new_fn_scope->FindHeadSymbol(*fn_type);
      auto const *const full = TypeRef::Of(*fn_type, *new_fn_scope).Symbol;
      sym->IndirectFnType = head != nullptr and head->Alias != nullptr and full != nullptr
        ? AstCloneShared(full->FqName())
        : fn_type;
      break;
    }
  }
}

auto spp::analyse::utils::monomorphization::ExpandClosedPack(
  FunctionPrototypeAst &new_fn_proto, Opt<packs::GivenPack const&> given_pack, ScopeManager &tm,
  CompilerMetaData &meta) -> void {
  auto &params = new_fn_proto.FnParamGroup->Params;
  const auto at = genex::find_if(params, [](auto const &p) { return p->template To<FunctionParameterVariadicAst>() != nullptr; });
  if (at == params.end()) { return; }

  auto &params_scope = *tm.CurrentScope->Children[0];
  const auto pack_name = (*at)->ExtractName();
  auto *const pack = params_scope.FindVarSymbol(FromPtr(pack_name.get()), true);
  if (not given_pack.has_value() or pack == nullptr or not pack->Pack.has_value() or pack->Pack->Open) { return; }

  // Each element's parameter, declared as a parameter is: a pack over a type pack ("..xs: Ts") types each as the
  // element the call gave, with the pack's convention; a pack of one element type ("..xs: S32", "..xs: T") as
  // that type, substituted, so an argument of another type is a mismatch.
  const auto conv = (*at)->Type.Get()->GetConvention();
  auto element_types = given_pack->Elems;
  if (not (*at)->template As<FunctionParameterVariadicAst>()->OverTypePack) {
    for (auto &element : element_types) { element = AstCloneShared((*at)->Type.Get()->WithoutConvention()); }
  }
  auto elements = Vec<Unique<FunctionParameterAst>>();
  auto ptm = tm.NewManagerAt(params_scope);
  for (auto const &[i, element] : element_types | genex::views::enumerate) {
    auto name = MakeShared<IdentifierAst>(pack_name->PosStart(), packs::PackElementName(*pack_name, i));
    auto var = MakeUnique<LocalVariableSingleIdentifierAst>(nullptr, name, nullptr);
    auto param = MakeUnique<FunctionParameterRequiredAst>(
      std::move(var), nullptr, element->WithConvention(AstClone(conv)));
    param->Stage7_AnalyseSemantics(ptm, meta);
    pack->Pack->Elements.emplace_back(std::move(name));
    elements.emplace_back(std::move(param));
  }

  const auto index = at - params.begin();
  params.erase(at);
  params.insert(params.begin() + index, std::make_move_iterator(elements.begin()), std::make_move_iterator(elements.end()));
}

auto spp::analyse::utils::monomorphization::ComputeIsConcrete(
  const TypeId args_id,
  FunctionPrototypeAst const &new_fn_proto,
  Opt<TypeAst const&> instance_self,
  ScopeManager &tm,
  CompilerMetaData &meta)
  -> bool {
  auto const *const new_fn_scope = tm.CurrentScope;
  const auto type_is_concrete = [&](TypeAst const &type) {
    // Only a type naming "Self" is read again: anything else would be a copy of itself.
    if (not instance_self.has_value() or not type_predicates::DoesTypeNameSelf(type)) {
      return type_predicates::IsTypeConcrete(type, *new_fn_scope);
    }
    const auto resolved = self_type::SubstituteSelf(type, instance_self, *new_fn_scope, tm, meta);
    return type_predicates::IsTypeConcrete(*resolved, *new_fn_scope);
  };

  // The arguments are asked the same way a class instantiation
  // asks them; a function goes on to check the signature it
  // ended up with, which a class has no equivalent of. Each is
  // read through the instance's own bindings first: an argument
  // defaulted to another ("Rhs=Self" on "Eq") names that one's
  // parameter, and is whatever the instance binds it to.
  const auto bindings = scopes::BindingsOfArgs(args_id);
  const auto args_concrete = genex::all_of(scopes::ArgsOf(args_id), [&](auto const &arg) {
    return arg.TypeVal != nullptr
      ? scopes::IsConcreteTypeId(scopes::SubstituteTypeId(arg.TypeVal, bindings))
      : scopes::IsConcreteCompId(scopes::SubstituteCompId(arg.CompVal, bindings));
  });
  return args_concrete
    and type_is_concrete(*new_fn_proto.ReturnType.Get())
    and genex::all_of(new_fn_proto.FnParamGroup->GetAllParams(), [&](auto *p) {
      return type_is_concrete(*p->Type.Get());
    });
}

auto spp::analyse::utils::monomorphization::CopyTemplateScope(
  Scope const &tmpl,
  const std::size_t depth,
  const bool own_below)
  -> Unique<Scope> {
  return MakeUnique<Scope>(tmpl, depth, own_below ? std::numeric_limits<std::size_t>::max() : 1uz);
}

auto spp::analyse::utils::monomorphization::RecordClosedBindings(
  GenericArgumentGroupAst &args,
  Scope const &scope)
  -> void {
  for (auto &arg : args.Args) {
    if (arg->KeywordName() == nullptr) { continue; }
    if (arg->IsCompArg()) {
      if (auto folded = scope.FoldedCompAstOf(*arg->CompVal.Get()); folded != nullptr) {
        arg->CompVal.Settle(std::move(folded));
      }
      continue;
    }
    if (arg->TypeVal->IsSelfType()) { continue; }

    // Only what depends on this scope's bindings: a generic,
    // or a type naming one. Anything else means the same
    // wherever it is read already, and one read here too early
    // ("U8" before its instance is made) would record the
    // template it reaches.
    auto const *const val_sym = scope.FindTypeSymbol(FromPtr(arg->TypeVal.get()));
    const auto written = arg->TypeVal->LastTypePart()->StampedTypeId();
    const auto names_generics = written != nullptr and DoesTypeIdNameAnyGnParams(written);
    if (not names_generics and (val_sym == nullptr or not val_sym->IsGn())) { continue; }

    // Its identity, not the class a binding links: one
    // still waiting on an alias's target ("T=U8" before
    // the "SizedInteger" instance is made) links only
    // that target's template.
    const auto ref = TypeRef::Of(*arg->TypeVal, scope);
    if (ref.Id == nullptr or ref.Symbol == nullptr or ref.Symbol->IsBareTemplate()) { continue; }
    if (not type_predicates::IsTypeConcrete(ref)) { continue; }
    const auto bound = scopes::BareOf(ref.Id);
    arg->TypeVal->StampTypeId(bound);
    arg->TypeVal->LastTypePart()->StampTypeId(bound);
  }
}

auto spp::analyse::utils::monomorphization::BindingTypeName(
  scopes::TypeIdArg const &arg)
  -> Shared<TypeIdentifierAst> {
  SPP_ASSERT(arg.Named);
  const auto by_param = arg.Slot != 0;
  if (by_param) {
    if (auto const *const param = scopes::FindGnTypeParamById(arg.Slot); param != nullptr) { return param->Name; }
  }
  auto name = MakeShared<TypeIdentifierAst>(0, scopes::ParamNameOf(arg.Slot), nullptr);
  if (by_param) { name->StampTypeId(scopes::ParamTypeId(arg.Slot)); }
  return name;
}

auto spp::analyse::utils::monomorphization::BindingCompName(
  scopes::TypeIdArg const &arg)
  -> Shared<IdentifierAst> {
  SPP_ASSERT(arg.Named);
  const auto by_param = arg.Slot != 0;
  if (by_param) {
    if (auto const *const param = scopes::FindGnCompParamById(arg.Slot); param != nullptr) { return param->Name; }
  }
  auto name = MakeShared<IdentifierAst>(0, scopes::ParamNameOf(arg.Slot));
  if (by_param) { name->StampCompId(scopes::ParamCompId(arg.Slot)); }
  return name;
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::CallArgsId(
  FunctionPrototypeAst const &fn_proto, const TypeId args_id,
  Opt<packs::GivenPack const&> given_pack,
  Opt<Scope const&> scope) -> TypeId {
  // Check if the type ids or the comp ids are a matching
  // pair (self-stating), allowing them to be filtered: the
  // parameter itself, bare ("ParamTypeId", "ParamCompId"),
  // read off the decoded value rather than interned to compare.
  const auto restates_own_param = [](scopes::TypeIdArg const &arg) {
    if (not arg.Named or arg.Slot == 0) { return false; }
    if (arg.TypeVal != nullptr) {
      return scopes::TypeParamIdOf(arg.TypeVal) == arg.Slot and scopes::HeaderOf(arg.TypeVal).Conv == 0;
    }
    return arg.CompVal != nullptr and arg.CompVal->Kind == scopes::CompKey::Part::Param
      and arg.CompVal->ParamId == arg.Slot;
  };

  // Prepare the new type key to be built for the function call
  // args id. Re-add all the type and comp generic args into it,
  // unless they are self-stating. Nothing dropped and no pack
  // is the same key; no arguments at all (an empty key, as a
  // solve with nothing to solve keys) is the template itself.
  auto key = scopes::TypeKey();
  auto dropped = false;
  for (auto const &arg : scopes::ArgsOf(args_id)) {
    if (restates_own_param(arg)) { dropped = true; }
    else { key.PushArg(arg); }
  }
  if (not dropped and not given_pack.has_value()) { return key.Words.empty() ? nullptr : args_id; }

  // The variadic function parameter's hidden type pack ("VariadicPackOf<xs>") is bound to the list of the types the
  // call passes ("given_pack").
  if (given_pack.has_value()) {
    const auto pack = fn_proto.FnParamGroup->GetVariadicParam();
    const auto pack_id = GnPackParamId(
      pack, packs::FnVariadicParamName(*pack->ExtractName()));
    const auto elems = given_pack->Elems
      | genex::views::transform([](auto const &e) -> TypeAst const* { return e.get(); })
      | genex::to<Vec>();
    key.PushArg({.Named = true, .Slot = pack_id, .TypeVal = scope->PackIdOfElements(elems)});
  }

  return key.Words.empty() ? nullptr : InternTypeKey(std::move(key));
}

auto spp::analyse::utils::monomorphization::CreateGnTypeSymbol(
  Shared<TypeIdentifierAst> const &name,
  const TypeId value,
  ScopeManager &sm,
  CompilerMetaData &meta)
  -> Shared<TypeSymbol> {
  // "Self" itself is left for what pins it, linking nothing; it records that it is "Self", so it keys as "Self"
  // ("KeyBinding"), what the parameter means here, rather than as a binding of the parameter.
  if (value == scopes::ParamTypeId(0)) {
    auto self_binding = MakeShared<TypeSymbol>(name, nullptr, nullptr, sm.CurrentScope, TypeKind::GnTypeArg);
    self_binding->BoundTypeId = value;
    return self_binding;
  }

  // A type pack is bound to its list, which is no type: nothing to link to, keyed as the list ("KeyBinding").
  if (scopes::IsPackTypeId(value)) {
    auto pack = MakeShared<TypeSymbol>(
      name, nullptr, nullptr, sm.CurrentScope, TypeKind::GnTypeArg, false, asts::utils::Visibility::kPublic);
    pack->BoundTypeId = value;
    return pack;
  }

  // What is filed under the identity. Only where nothing usable is (an instantiation not made yet, or an alias whose
  // target is not resolved yet) is its spelling read, which makes what is missing: an alias whose own stage 4 has
  // not run ("U8" bound in "Str" before the number module's aliases are resolved) is resolved now
  // ("TypeStatementAst::ResolveTargetEarly"), so a binding is always made to the target itself.
  auto const &scope = *sm.CurrentScope;
  auto written = Shared<TypeAst>(nullptr);
  const auto spelled = [&]() -> Shared<TypeAst> const& {
    if (written == nullptr) { written = scope.TypeAstOf(value); }
    return written;
  };
  auto *true_val_sym = scope.FindTypeSymbolById(scopes::BareOf(value));
  if ((true_val_sym == nullptr or not true_val_sym->IsBindTarget()) and spelled() != nullptr) {
    if (auto *const found = scope.FindTypeSymbol(FromPtr(written.get())); found != nullptr) { true_val_sym = found; }
    auto ref = TypeRef::Of(*written, scope);
    if ((ref.Symbol == nullptr or not ref.Symbol->IsBindTarget()) and true_val_sym != nullptr
      and true_val_sym->Alias != nullptr and true_val_sym->Alias->Stmt != nullptr) {
      true_val_sym->Alias->Stmt->ResolveTargetEarly(*true_val_sym, sm, meta);
      ref = TypeRef::Of(*written, scope);
    }
    if (ref.Symbol != nullptr and ref.Symbol->IsBindTarget()) { true_val_sym = ref.Symbol; }

    // An instance not made yet ("SizedInteger[w=8_u32, ..]" for "U8", before anything has named it) is made by
    // analysing it, as an alias's target is when it is resolved early, from a clean context; the checks are
    // relaxed as for any substituted type ("AnalyseSubstitutedType").
    if ((true_val_sym == nullptr or not true_val_sym->IsBindTarget())
      and scopes::HeaderOf(value).Kind == TypeKey::Tag::Inst) {
      const auto made = AstCloneShared(written);
      {
        const auto _meta_guard = MetaGuard(meta);
        meta.ResetContext();
        meta.IgnoreAccessModifierViolations = true;
        meta.SkipSubstitutedConstraintChecks = true;
        made->Stage7_AnalyseSemantics(sm, meta);
      }
      ref = TypeRef::Of(*made, scope);
      if (ref.Symbol != nullptr and ref.Symbol->IsBindTarget()) { true_val_sym = ref.Symbol; }
    }
  }

  auto sym = MakeShared<TypeSymbol>(
    name, nullptr, nullptr, sm.CurrentScope, TypeKind::GnTypeArg, false, asts::utils::Visibility::kPublic,
    static_cast<asts::ConventionTag>(scopes::HeaderOf(value).Conv));
  if (true_val_sym != nullptr) { sym->BindTo(*true_val_sym); }

  // A binding to a borrow of "Self" ("&Self") links nothing: its identity is its only record ("IsBoundToSelf").
  if (sym->LinkedSymbol() == sym.get() and scopes::BareOf(value) == scopes::ParamTypeId(0)) {
    sym->BoundTypeId = value;
    return sym;
  }

  // Its identity, keyed here once, as a comp binding's is ("CreateGnCompSymbol"): reading the binding then needs no
  // lookup. Null where the key does not resolve yet, which is then keyed where it is read.
  sym->BoundTypeId = sm.CurrentScope->TypeIdOfSymbol(*sym);
  return sym;
}

auto spp::analyse::utils::monomorphization::CreateGnCompSymbol(
  Shared<IdentifierAst> const &name,
  const CompId value,
  Scope const &scope,
  ScopeManager &sm,
  CompilerMetaData &meta,
  Opt<VariableSymbol const&> param)
  -> Shared<VariableSymbol> {
  // The value as its identity spells it: folded already where it folds ("n + 1_uz" with "n" bound to "1_uz" is
  // "2_uz"), and a bound comp generic it names read as what it is bound to where it was keyed ("SizedInteger[w]" in
  // a "[cmp w: U32]" instance binds 32).
  auto bound = sm.CurrentScope->CompAstOf(value);
  if (bound == nullptr) { Ice(*name, *sm.CurrentScope, "a comp argument's value has no expression to spell it"); }

  // A template's comp pack is typed as its open tuple; each element is what it declares ("PackInfo").
  auto const *const declared = not param.has_value() ? nullptr
    : param->Pack.has_value() ? param->Pack->Element.get() : param->Type.get();
  const auto declared_id = declared != nullptr ? sm.CurrentScope->TypeIdOf(*declared) : nullptr;
  auto type = Shared<TypeAst>(nullptr);
  // A pack forwarded unbound ("A[ns]" in the template) is
  // not a tuple yet, and keeps its element type.
  // One of a type this instance binds ("cmp n: T") is of what "T" is bound to.
  const auto bound_type_id = declared != nullptr and not scopes::IsClosedTypeId(declared_id)
    ? scope.TypeIdOf(*declared)
    : nullptr;
  if (scopes::IsClosedTypeId(bound_type_id)) { type = sm.CurrentScope->TypeAstOf(bound_type_id); }
  else if (not scopes::IsClosedTypeId(declared_id)) { type = bound->InferType(sm, meta); }
  else if (not param->IsVariadic or bound->To<asts::TupleLiteralAst>() == nullptr) {
    type = AstCloneShared(declared);
  }
  else {
    auto elems = Vec<Shared<TypeAst>>();
    for (auto i = 0uz; i < packs::CompPackElements(*bound).size(); ++i) {
      elems.emplace_back(AstCloneShared(declared));
    }
    type = asts::generate::common_types::TupleType(declared->PosStart(), std::move(elems));
  }

  auto sym = MakeShared<VariableSymbol>(
    name, std::move(type), sm.CurrentScope, VariableKind::GnCompArg, false, asts::utils::Visibility::kPublic);
  sym->CompTimeValue = std::move(bound);
  comp_generics::SettleValueType(*sym->CompTimeValue, *sym, *sm.CurrentScope);

  // Its identity, keyed here once, as a type binding's link
  // is resolved where its argument is written: reading the
  // binding then needs no lookup and no scope. A value naming
  // a constant that cannot be read yet keys differently once
  // it can, so it is left to be keyed where it is read. A
  // comp pack's is its list, as given: an instance binds its
  // value to its tuple, which keys as a tuple. A closed value
  // spells and keys back to itself, so is kept as it is.
  const auto bound_id = scopes::IsPackCompId(value) or scopes::IsClosedCompId(value)
    ? value
    : sm.CurrentScope->CompIdOf(*sym->CompTimeValue);
  sym->BoundCompId = scopes::IsReadableCompId(bound_id) ? bound_id : nullptr;
  return sym;
}

auto spp::analyse::utils::monomorphization::BindParam(
  auto &binding,
  auto old,
  auto &&inherited)
  -> void {
  if (old.has_value() and old->ParamId() != 0) { binding.BindsParamId = old->ParamId(); }
  else if (auto const *const param = inherited(); param != nullptr) { binding.BindsParamId = param->ParamId(); }
}

auto spp::analyse::utils::monomorphization::RegisterGnTypeSymbol(
  Scope &scope,
  Shared<TypeSymbol> const &binding)
  -> void {
  const auto old = scope.RemTypeSymbol(*binding->Name);
  if (old != nullptr) {
    binding->TypeConstraints = AstCloneVecShared(old->TypeConstraints);
    binding->IsVariadic = old->IsVariadic;
  }
  BindParam(*binding, FromPtr(old.get()), [&] {
    return scope.Parent != nullptr ? scope.Parent->FindTypeSymbol(FromPtr(binding->Name.get())) : nullptr;
  });
  scope.AddTypeSymbol(binding);
}

auto spp::analyse::utils::monomorphization::RegisterGnCompSymbol(
  Scope &scope,
  Shared<VariableSymbol> const &binding)
  -> void {
  const auto old = scope.RemVarSymbol(*binding->Name);
  if (old != nullptr) {
    binding->CompConstraints = old->CompConstraints;
    binding->IsVariadic = old->IsVariadic;
  }
  BindParam(*binding, FromPtr(old.get()), [&] {
    return scope.Parent != nullptr ? scope.Parent->FindVarSymbol(FromPtr(binding->Name.get())) : nullptr;
  });
  scope.AddVarSymbol(binding);
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::BindInstance(
  Scope &scope, Vec<TypeId> const &args_ids,
  Opt<Scope&> self_of, ScopeManager &sm,
  CompilerMetaData &meta) -> void {
  for (const auto args_id : args_ids) {
    // Extract the interned argument ids as a Type id, into a
    // vector of "TypeIdArg" objects.
    const auto args = scopes::ArgsOf(args_id);

    for (auto const &arg : args) {
      if (not arg.Named) { Ice(*scope.AstNode, *sm.CurrentScope, "Unnamed generic argument at instantiation"); }
    }

    // Create a new generic type symbol per generic type arg, every one made before any is registered, as the comp
    // ones below are: an argument naming a parameter this scope binds means the asker's parameter. The types are all
    // registered before the comps, whose declared types ("cmp n: T") read the bound type.
    auto type_syms = Vec<Shared<TypeSymbol>>();
    for (auto const &arg : args) {
      if (arg.TypeVal == nullptr) { continue; }
      const auto name = BindingTypeName(arg);
      type_syms.emplace_back(CreateGnTypeSymbol(name, arg.TypeVal, sm, meta));
    }
    for (auto const &sym : type_syms) { RegisterGnTypeSymbol(scope, sym); }

    // Create a new generic comp symbol per generic comp arg, every one keyed before any is registered: an argument
    // naming a parameter this scope binds means the asker's parameter, so keyed after an earlier binding, "b := a"
    // of "P[b, a]" in "P[a, b]"'s own block would read "a" as that binding and bind "b" to "b" too.
    auto comp_syms = Vec<Shared<VariableSymbol>>();
    for (auto const &arg : args) {
      if (arg.CompVal == nullptr) { continue; }
      const auto name = BindingCompName(arg);
      auto const *const param = scopes::FindGnCompParamById(arg.Slot);
      comp_syms.emplace_back(CreateGnCompSymbol(name, arg.CompVal, scope, sm, meta, FromPtr(param)));
    }
    for (auto const &sym : comp_syms) { RegisterGnCompSymbol(scope, sym); }
  }

  // Finally add the "Self" symbol if required.
  if (self_of.has_value()) {
    scope.AddTypeSymbol(
      self_type::MakeSelfTypeSymbol(self_of, scope, 0));
  }
}

auto spp::analyse::utils::monomorphization::AnalyseSubstitutedType(
  TypeAst &type,
  ScopeManager &tm,
  CompilerMetaData &meta,
  const bool ignore_access)
  -> void {
  const auto _meta_guard = MetaGuard(meta);
  meta.IgnoreAccessModifierViolations = meta.IgnoreAccessModifierViolations or ignore_access;
  meta.SkipSubstitutedConstraintChecks = true;
  meta.AllowBorrowedTypeArgs = true;
  type.Stage7_AnalyseSemantics(tm, meta);
}

auto spp::analyse::utils::monomorphization::ReadVarSymbolTypes(
  Scope const &scope, ScopeManager &tm, CompilerMetaData &meta,
  Opt<TypeAst const&> self_type, const bool is_cls,
  scopes::GenericSubst const &class_args) -> void {
  // "Self" is parameter 0, bound beside the class's own: "self: Self" in "sup [cmp w: U32] SizedInteger[w,
  // false]" is "SizedInteger[w, false]", then "SizedInteger[64_u32, false]"; "Vec[Self]" in "Node[S32]" is
  // "Vec[Node[S32]]". The template resolves its own in stage 7, so a copy taken earlier - a comp expression in a
  // signature, checked in stage 6 - still holds the bare "Self", which means nothing outside it.

  // A class's types are read through its own scope's bindings, so only anything else needs these.
  auto bindings = class_args;
  if (not is_cls and self_type.has_value()) { scopes::BindSelf(bindings, *self_type, scope); }

  // Iterate each variable symbol on the type (these are the
  // class's fields as variable symbols). They will have
  // their type assigned from the (analysed) class's field's
  // type asts. Ignore variable symbols from "cmp" generics.
  // A class's attributes are typed by the attribute pass once
  // declarations resolve ("ClassAttributeAst::Stage7"), which
  // analyses the clone's own attribute and gives the symbol its
  // type: reading them here as well would be thrown away.
  const auto attrs_typed_later = is_cls and meta.CurrentStage >= CompilerStage::kResolveDeclarations;
  for (auto const &scoped_sym : scope.GetAllVarSymbols(true)) {
    if (scoped_sym->Type == nullptr) { continue; }
    if (attrs_typed_later and scoped_sym->Kind == VariableKind::Attribute) { continue; }

    // A comp binding is typed as it is made ("CreateGnCompSymbol"): its parameter's closed type or its value's, already
    // analysed (stamped), which reading again would spell and analyse whole for the same identity. One assembled
    // there (a comp pack's tuple) is not yet, so is read.
    if (scoped_sym->Kind == VariableKind::GnCompArg and scoped_sym->Type->LastTypePart()->StampedTypeId() != nullptr) {
      continue;
    }

    // A class's own copy of each type, read through its own
    // scope ("Self" included); anything else's read through
    // its bindings.
    if (is_cls) {
      scoped_sym->Type = AstCloneShared(scoped_sym->Type);
    }
    else {
      scoped_sym->Type = type_resolution::ReadType(
        *scoped_sym->Type, ExprSubst::In(scope, bindings));
    }
    if (meta.CurrentStage >= CompilerStage::kResolveDeclarations) {
      // Note: DO NOT inline "analysed_type", because the scoped_sym->Type
      // can change during the analysis that uses it, leaving the original
      // dereference pointing to garbage.
      const auto analysed_type = scoped_sym->Type;
      AnalyseSubstitutedType(*analysed_type, tm, meta, false);
    }
  }
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::CreateGnFnScope(
  Scope const &old_fun_scope, const TypeId args_id,
  ScopeManager const &sm, CompilerMetaData &meta)
  -> Unique<Scope> {
  // Create the new scope for the generic instantiation of the
  // function's generic base (template) scope.
  auto new_fun_scope = CopyTemplateScope(old_fun_scope, 1uz, true);
  const auto new_fun_scope_ptr = new_fun_scope.get();

  // Bind the generic parameters, against the instantiation
  // itself.
  auto tm = sm.NewManagerAt(FromPtr(new_fun_scope_ptr));
  BindInstance(*new_fun_scope_ptr, {args_id}, Nullopt, tm, meta);

  // Read what the copy inherited through the bindings: the
  // root's symbols, then the function scope's. "Self" means
  // one thing across the instantiation, so it is looked up
  // once, from the root. This is for the wrapping sup scope.
  const auto self_type = new_fun_scope_ptr->FindEnclosingSelfType();
  ReadVarSymbolTypes(*new_fun_scope_ptr, tm, meta, FromPtr(self_type.get()));

  // Remove the old bindings from the cloned function scope
  // so the new type ids line up (re-add them afterwards in
  // the following block.
  auto &fn_scope = *new_fun_scope_ptr->Children[0];
  for (auto const &arg : scopes::ArgsOf(args_id)) {
    if (arg.TypeVal != nullptr) { ignore = fn_scope.RemTypeSymbol(*BindingTypeName(arg)); }
    else { ignore = fn_scope.RemVarSymbol(*BindingCompName(arg)); }
  }
  auto stm = sm.NewManagerAt(fn_scope);
  ReadVarSymbolTypes(fn_scope, stm, meta, FromPtr(self_type.get()));
  return new_fun_scope;
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::SpelledCompSizeOf(
  const scopes::CompId id, const std::size_t cap,
  Map<scopes::TypeId, std::size_t> &memo) -> std::size_t {
  using namespace spp::analyse::scopes;
  if (id == nullptr) { return 1uz; }
  auto size = id->Kind == CompKey::Part::Member ? SpelledSizeOf(TypeIdOfWord(id->Type), cap, memo) : 1uz;
  for (auto const *kid : id->Kids) {
    if (size >= cap) { break; }
    size += SpelledCompSizeOf(kid, cap, memo);
  }
  return std::min(size, cap);
}

auto spp::analyse::utils::monomorphization::SpelledSizeOf(
  const scopes::TypeId id, const std::size_t cap,
  Map<scopes::TypeId, std::size_t> &memo) -> std::size_t {
  using namespace spp::analyse::scopes;

  // Use a memoised result if it exists to save on running
  // the function again when there's no need to.
  if (id == nullptr) { return 0uz; }
  if (const auto hit = memo.find(id); hit != memo.end()) { return hit->second; }

  // An argument list (headed by its first argument, named
  // "Arg" or positional "Pos") is its own arguments; anything
  // else is its head and the arguments it holds.
  auto const &head = HeaderOf(id);
  const auto args = head.Kind == TypeKey::Tag::Arg or head.Kind == TypeKey::Tag::Pos
    ? id
    : head.Args;

  // Recursively measure the size of the arguments by number
  // of nodes within the id being inspected.
  auto size = 1uz;
  if (args != nullptr) {
    for (auto const &arg_id : ArgsOf(args)) {
      size += arg_id.TypeVal != nullptr
        ? SpelledSizeOf(arg_id.TypeVal, cap, memo)
        : SpelledCompSizeOf(arg_id.CompVal, cap, memo);
      if (size >= cap) { break; }
    }
  }

  // For a type pack's list its elements (a variant's members
  // are its pack's), adding the found size into the accumulation.
  for (const auto elem : head.PackElements) {
    if (size >= cap) { break; }
    size += SpelledSizeOf(elem, cap, memo);
  }

  // Memoise the size against the id, and return the size.
  // Todo: maybe make this memoization a bit longer lasting?
  size = std::min(size, cap);
  memo.emplace(id, size);
  return size;
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::EnforceFnInstantiationBounded(
  FunctionPrototypeAst const &tmpl,
  Opt<FunctionPrototypeAst::GenericSubstitution const&> requested_by,
  const TypeId args_id) -> std::size_t {
  // Walk up the request chain until we reach an instance of
  // the same template, and take its depth (+1 for this
  // instance). This counts how many instances of the template
  // are nested in the chain, so for "f[T] -> g -> f[Vec[T]]",
  // "f" now has a depth of 2 (moved through entire chain).
  auto depth = 1uz;
  for (auto r = ToPtr(requested_by); r != nullptr; r = r->RequestedBy) {
    if (r->Proto->GetNonGnImpl() == &tmpl) {
      depth = r->Depth + 1;
      break;
    }
  }

  // Raise an error if we have exceeded the maximum generic
  // instantiation depth for a function.
  spp::RaiseIf<errors::SppGenericInstantiationDepthError>(
    depth > kMaxFnInstantiationDepth,
    ERR_ARGS(*tmpl.Name));

  // Raise an error if we have exceeded the number of parts
  // within the generic args id, which prevents infinite
  // tuple expansions etc.
  auto memo = spp::Map<scopes::TypeId, std::size_t>();
  spp::RaiseIf<errors::SppGenericInstantiationDepthError>(
    SpelledSizeOf(args_id, kMaxInstantiationSize, memo) >= kMaxInstantiationSize,
    ERR_ARGS(*tmpl.Name));

  // Return the depth so it can be bound into the generic
  // substitution of the function, for further tracking like
  // the usage above.
  return depth;
}

SPP_MOD_BEGIN
spp::analyse::utils::monomorphization::InstantiationDepth::InstantiationDepth(
  TypeAst const &at) :
  _Depth(instantiation_depth, instantiation_depth + 1) {
  // "_Depth" is built, so a throw here restores the depth too.
  RaiseIf<errors::SppGenericInstantiationDepthError>(instantiation_depth > kMaxClsInstantiationDepth, ERR_ARGS(at));
}

SPP_MOD_END

auto spp::analyse::utils::monomorphization::StartInstantiatingOnRead(
  ScopeTree &tree, const CompilerStage stage) -> void {
  _OnRead = InstantiatingOnRead{.Tree = &tree, .Stage = stage};
}

auto spp::analyse::utils::monomorphization::StopInstantiatingOnRead() -> void {
  _OnRead = InstantiatingOnRead();
}

auto spp::analyse::utils::monomorphization::InstantiateForScope(
  const TypeId id, Scope const &scope)
  -> TypeSymbol* {
  if (_OnRead.Tree == nullptr) { return nullptr; }

  // Made already under that identity: nothing to make.
  if (const auto made = scope.FindTypeSymbolById(id); made != nullptr) { return made; }

  // Made in the global scope, where the instantiation is made, as the stage making it would make it.
  auto tm = ScopeManager(*_OnRead.Tree);
  auto stage_meta = CompilerMetaData();
  stage_meta.CurrentStage = _OnRead.Stage;
  return MakeFromId(id, scope, tm, stage_meta);
}

auto spp::analyse::utils::monomorphization::MakeConstantOwners(
  const TypeId id, Scope const &scope, ScopeManager &tm, CompilerMetaData &meta) -> void {
  for (auto const &arg : scopes::ArgsOf(scopes::HeaderOf(id).Args)) {
    if (arg.CompVal == nullptr) { continue; }
    auto owners = Vec<TypeId>();
    ignore = arg.CompVal->Any([&owners](scopes::CompKey const &part) {
      if (part.Kind == scopes::CompKey::Part::Member) { owners.emplace_back(scopes::TypeIdOfWord(part.Type)); }
      return false;
    });
    for (const auto owner : owners) {
      if (owner == nullptr or not scopes::IsConcreteTypeId(owner)) { continue; }
      if (scope.FindTypeSymbolById(owner) == nullptr) { MakeFromId(owner, scope, tm, meta); }
    }
  }
}

auto spp::analyse::utils::monomorphization::MakeFromId(
  const TypeId id, Scope const &scope, ScopeManager &tm, CompilerMetaData &meta) -> TypeSymbol* {
  // The name the identity stands for.
  const auto type = scope.TypeAstOf(id);
  if (type == nullptr) { return nullptr; }

  // A class's instance is made from its identity: its template and arguments are already read, named and solved, so
  // nothing is looked up, named, solved or keyed again. Only the arguments are analysed (where "tm" reads them, as the
  // instance binds them), with checks relaxed as for any substituted type ("AnalyseSubstitutedType").
  auto const &head = scopes::HeaderOf(id);
  auto *const tmpl = head.Kind == TypeKey::Tag::Inst ? head.Symbol() : nullptr;
  auto &name = *type->LastTypePart();
  auto const *const pack = tmpl != nullptr and tmpl->Type != nullptr ? tmpl->Type->GnParamGroup->GetVariadicParam() : nullptr;
  const auto all_named = genex::all_of(name.GnArgGroup->Args, [pack](auto const &arg) {
    // A pack's elements are positional, of either kind ("Scope::TypeAstOf").
    const auto is_named = arg->KeywordName() != nullptr;
    return is_named or (pack != nullptr and arg->IsTypeArg() == pack->IsTypeParam());
  });
  if (tmpl != nullptr and tmpl->Alias == nullptr and tmpl->Kind == TypeKind::Cls and tmpl->Type != nullptr) {
    if (all_named) {
      const auto _depth = InstantiationDepth(name);
      const auto _meta_guard = MetaGuard(meta);
      meta.IgnoreAccessModifierViolations = true;
      meta.SkipSubstitutedConstraintChecks = true;
      meta.AllowBorrowedTypeArgs = true;
      meta.TypeAnalysisTypeScope = nullptr;
      name.GnArgGroup->Stage7_AnalyseSemantics(tm, meta);

      // An argument naming a constant read through another instance ("Other[Wrap[3_uz]::n]") is unresolved until
      // that instance is made, which analysing the arguments has just done: keyed again, the instance is made (or
      // found) under the identity it resolves to. Made under the unresolved one, nothing could look it up
      // ("FindTypeSymbolById"), so a blanket "sup [T: C] T ext I" binding "T" to it while attaching asked for it
      // again, and again, until E109.
      auto made_id = id;
      if (id->HasUnresolved) {
        MakeConstantOwners(id, scope, tm, meta);
        if (const auto resolved = tm.CurrentScope->TypeIdOf(*type); resolved != nullptr) { made_id = resolved; }
      }
      return FindOrMakeClsInstance(name, tmpl->SharedFromThis<TypeSymbol>(), made_id, tm, meta);
    }
  }

  // An alias's arguments bind its own parameters, and a variant is normalised as it is analysed: the name is analysed
  // as one written there, and made under the identity that gives it. Its written identity is cleared, so it is
  // resolved rather than read back.
  type->StampTypeId(nullptr);
  name.StampTypeId(nullptr);
  AnalyseSubstitutedType(*type, tm, meta, true);
  return scope.FindTypeSymbolById(name.StampedTypeId());
}

/// [CHECKED]
auto spp::analyse::utils::monomorphization::MonomorphiseToFixedPoint(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Drain the list of functions who own monomorphised versions,
  // and generate them, allowing LLVM IR to be created in the
  // following stages. This is a fixed point drain so all comp-
  // folding is handled beforehand.
  // Taken in the order they were recorded, so an error in one
  // instantiation is reported against the call for it rather
  // than an unrelated later one. Membership is dropped as the
  // entry is taken, not when it was recorded, so a template
  // instantiated again while it is being drained is recorded
  // afresh rather than skipped. Released once drained, so a
  // later compilation in the same process starts empty.
  while (_Cursor < _Pending.size()) {
    const auto fn_template = _Pending[_Cursor++];
    _Queued.erase(fn_template);
    fn_template->AnalysePendingGnSubstitutions(sm, meta);
  }
  ClearInstantiations();
}

auto spp::analyse::utils::monomorphization::AliasTargetOf(
  TypeSymbol const &alias,
  const TypeId args_id,
  ScopeManager &sm,
  CompilerMetaData &meta) -> Shared<TypeAst> {
  const auto target = aliases::InstanceTargetIdOf(alias, args_id);
  auto spelled = target != nullptr ? sm.CurrentScope->TypeAstOf(target) : nullptr;
  if (spelled == nullptr) {
    Ice(*alias.Name, *sm.CurrentScope, "an instance of a generic alias has no target");
  }
  spelled->Stage7_AnalyseSemantics(sm, meta);
  return spelled;
}

auto spp::analyse::utils::monomorphization::InstanceNameOf(
  TypeIdentifierAst &type_part,
  const TypeId args_id,
  Scope const &scope) -> Shared<TypeIdentifierAst> {
  // Stamp the arguments with what they mean where they are
  // written, before anything below copies them.
  for (auto const *arg : type_part.GnArgGroup->GetTypeArgs()) {
    type_resolution::StampTypeParts(*arg->TypeVal, scope);
  }
  for (auto const *arg : type_part.GnArgGroup->GetCompArgs()) {
    type_resolution::StampCompParts(*arg->CompVal.Get(), scope);
  }

  // The clone names the instantiation; it is not written where
  // the instantiation is used, so it answers no access check
  // there - a private "Box[S32]" reached inside std's
  // "Vec[Box[S32]]" body is not std naming "Box".
  const auto name_clone = AstCloneShared(&type_part);
  name_clone->ClearSourceWritten();

  // Recorded in terms that mean the same wherever it is read ("RecordClosedBindings"). The use site keeps its own node,
  // resolved on read. The clone's arguments may have changed, so it keeps no written identity.
  // A closed instance is shared by every spelling of it, so it is named by its identity's arguments, which mean the
  // same wherever they are read; an open one's name is in its own terms already.
  const auto built = scopes::IsClosedTypeId(args_id) ? scope.TypeAstOf(args_id) : nullptr;
  if (built != nullptr) {
    // Each pointing where it was written, so an error over one points there.
    auto group = AstClone(built->LastTypePart()->GnArgGroup);
    for (auto const &arg : group->Args) {
      auto const *const written = arg->KeywordName() != nullptr
        ? name_clone->GnArgGroup->At(arg->KeywordName()->ToString().c_str())
        : nullptr;
      if (arg->IsTypeArg() and written != nullptr and written->IsTypeArg()) {
        arg->TypeVal = TypeAst::WithSourceSpanOf(std::move(arg->TypeVal), *written->TypeVal);
      }
    }
    name_clone->GnArgGroup = std::move(group);
  }
  else { RecordClosedBindings(*name_clone->GnArgGroup, scope); }
  name_clone->StampTypeId(nullptr);
  return name_clone;
}

auto spp::analyse::utils::monomorphization::AttachInstanceScope(
  Unique<Scope> &&new_cls_scope,
  Shared<TypeSymbol> const &new_cls_sym,
  Shared<AliasInfo> &&new_alias) -> void {
  // An aliased type is attached where the alias was written, so
  // that the alias and the type it maps to are reachable from
  // each other; anything else sits beside its own template. It
  // is not filed in a symbol table: a name with arguments is
  // found by identity ("TypeSymbol::Instances"), and a table is
  // keyed by bare names, where it would shadow its template.
  if (new_alias != nullptr) {
    new_alias->TrackingScope->Children.emplace_back(std::move(new_cls_scope));
    new_cls_sym->Alias = std::move(new_alias);
    return;
  }
  new_cls_scope->Parent->Children.emplace_back(std::move(new_cls_scope));
}

auto spp::analyse::utils::monomorphization::InstanceBoundArgs(
  TypeSymbol const &new_cls_sym,
  const TypeId args_id) -> Vec<TypeId> {
  // A "list of generic lists": the instantiation's args first
  // (a variant's, its pack of members).
  auto bound_args = Vec<TypeId>{scopes::HeaderOf(args_id).Args};

  // For an alias, another layer: the type statement's mapping
  // from its parameters into its target's arguments.
  if (auto const &alias = new_cls_sym.Alias; alias != nullptr and alias->Resolved != nullptr) {
    const auto target_id = alias->Resolved->LastTypePart()->StampedTypeId();
    if (target_id != nullptr and scopes::HeaderOf(target_id).Kind == TypeKey::Tag::Inst) {
      const auto args = scopes::HeaderOf(target_id).Args;
      if (genex::all_of(scopes::ArgsOf(args), [](auto const &arg) { return arg.Named; })) {
        bound_args.emplace_back(args);
      }
    }
  }
  return bound_args;
}

auto spp::analyse::utils::monomorphization::FindOrMakeClsInstance(
  TypeIdentifierAst &type_part, Shared<TypeSymbol> const &old_cls_sym,
  const TypeId args_id, ScopeManager &sm,
  CompilerMetaData &meta) -> TypeSymbol* {
  // Made already under that identity: nothing to make.
  if (const auto made = sm.CurrentScope->FindTypeSymbolById(args_id); made != nullptr) { return made; }

  // Bounded in size as a function's instantiation is ("EnforceFnInstantiationBounded"): a class whose blocks or
  // attributes name a doubling instance of itself ("Box[(T, T)]") grows faster than its depth is bounded, so is
  // refused before it is spelled. Reported where the instantiation was asked for, as the name growing may be std's
  // ("Tup" of a growing pack).
  auto size_memo = Map<TypeId, std::size_t>();
  if (SpelledSizeOf(args_id, kMaxInstantiationSize, size_memo) >= kMaxInstantiationSize) {
    auto const *const asked_at = errors::InstantiatedFrom();
    Raise<errors::SppGenericInstantiationDepthError>(ERR_ARGS(asked_at != nullptr ? *asked_at : type_part));
  }

  // An alias whose target is one of its own parameters ("type
  // Id[T] = T") has no class behind it to copy: an instantiation
  // of it is its target under the arguments ("Id[Bool]" is "Bool").
  // Not a workaround, just a bit of a messy way it has to be done.
  if (old_cls_sym->Alias != nullptr) {
    const auto written = old_cls_sym->AliasTargetId(nullptr);
    if (written != nullptr and scopes::HeaderOf(written).Kind == scopes::TypeKey::Tag::TypeParam) {
      const auto spelled = AliasTargetOf(*old_cls_sym, args_id, sm, meta);
      return sm.CurrentScope->FindTypeSymbol(FromPtr(spelled.get()));
    }
  }

  spp::utils::stats::Bump(spp::utils::stats::Counter::ClsInstancesMade);

  // What an instance is made of is substituted, not written
  // ("CompilerMetaData::AllowBorrowedTypeArgs"). An error making
  // it is also shown at the outermost name asking for it.
  const auto _borrow_guard = MetaGuard(meta);
  meta.AllowBorrowedTypeArgs = true;
  const auto _instantiated_from = errors::InstantiatedFromGuard(type_part);

  // 1. Named as the instantiated type rather than the template,
  // and its scope copied alone (no descendants), keeping the
  // template's own non-generic scope: the class itself, or for an
  // alias, the class the alias names.
  const auto name_clone = InstanceNameOf(type_part, args_id, *sm.CurrentScope);
  const auto old_cls_scope = old_cls_sym->LinkedScope
    ? old_cls_sym->LinkedScope
    : old_cls_sym->ScopeDefinedIn;
  auto new_cls_scope = CopyTemplateScope(*old_cls_scope, 0uz, false);
  const auto new_cls_scope_ptr = new_cls_scope.get();
  new_cls_scope_ptr->Name = ScopeTypeIdentifierName(name_clone);

  /** SYMBOL LOGIC **/

  // Create a new class symbol, based on the new class scope,
  // and copy over important information, including a property
  // derivation link. Then link the template/instances together
  // at the symbol level.
  // Where it is declared is where its super scopes are matched (lazily, "AttachSpecificSuperScopesImpl"). An instance
  // over the asker's own generics ("Tup[T, U]" in "zip[U]") is read where they mean something: the asker's scope, a
  // template's, which stays. A concrete one reads the same anywhere, and the asker's scope can be discarded (a
  // function's body scopes are rebuilt per instantiation), so it is declared where its template is.
  const auto declared_in = scopes::IsConcreteTypeId(args_id) ? old_cls_sym->ScopeDefinedIn : sm.CurrentScope;
  const auto new_cls_sym = MakeShared<TypeSymbol>(
    name_clone, AstAs<ClassPrototypeAst>(new_cls_scope->AstNode),
    new_cls_scope.get(), declared_in, old_cls_sym->Kind,
    old_cls_sym->Markers.Copyable);
  new_cls_sym->DerivesFromSymbol = old_cls_sym;
  new_cls_sym->InstanceOf = old_cls_sym.get();
  new_cls_sym->Markers.DeclaredAbi = old_cls_sym->Markers.DeclaredAbi;
  new_cls_sym->Id = args_id;
  new_cls_sym->IsConcrete = scopes::IsConcreteTypeId(args_id);
  if (const auto tmpl = scopes::HeaderOf(args_id).Symbol(); tmpl != nullptr) {
    tmpl->Instances[scopes::BareOf(args_id)] = new_cls_sym.get();
  }
  new_cls_scope_ptr->LinkedTypeSymbol = new_cls_sym;

  /** ALIAS LOGIC **/

  // An instantiation of a generic alias is the same alias under
  // substituted arguments.
  auto new_alias = Shared<AliasInfo>(nullptr);
  if (old_cls_sym->Alias != nullptr) {
    new_alias = MakeShared<AliasInfo>(*old_cls_sym->Alias); // Copy
    new_alias->Resolved = AliasTargetOf(*old_cls_sym, args_id, sm, meta);
  }

  // 2. Attach the instantiation to the scope tree.
  AttachInstanceScope(std::move(new_cls_scope), new_cls_sym, std::move(new_alias));

  // Run the sup scope attachment logic if we are at the stage
  // where that is applicable.
  if (meta.CurrentStage >= CompilerStage::kAttachSupScopes) {
    sup_attachment::AttachSpecificSuperScopes(*new_cls_scope_ptr, sm, meta);
  }

  /** AST LOGIC **/

  // Register the instantiation's own ast against the template.
  // Its parameter list is emptied, which is what marks it as
  // an instantiation rather than the template it was cloned from.
  auto new_ast = AstClone(AstAs<ClassPrototypeAst>(old_cls_scope->AstNode));
  new_ast->SetAstScope(*new_cls_scope_ptr);
  new_ast->GnParamGroup->Params.clear();
  const auto new_ast_ptr = new_ast.get();
  old_cls_sym->Type->AddGnSubstitution(
    {.InstanceScope = new_cls_scope_ptr, .Proto = std::move(new_ast)});

  /** GENERIC INJECTION LOGIC **/

  // Bind all the args into the type and its scope.
  BindInstance(
    *new_cls_scope_ptr, InstanceBoundArgs(*new_cls_sym, args_id), FromPtr(new_cls_scope_ptr), sm, meta);

  // Todo: an aliased instantiation arguably wants its substituted types read through the scope the alias maps onto,
  //  rather than its own. The branch that did that was dead (it tested a unique_ptr that had already been moved into
  //  the symbol), so it is left out here rather than silently switched on.

  // 4. Read what the clone inherited through the bindings
  // the attribute symbols, and the attribute asts they came
  // from.
  auto tm = sm.NewManagerAt(FromPtr(new_cls_scope_ptr));
  ReadVarSymbolTypes(*new_cls_scope_ptr, tm, meta, Nullopt, true);

  if (meta.CurrentStage >= CompilerStage::kResolveDeclarations) {
    for (const auto attr : new_ast_ptr->Impl->Members
         | genex::views::ptr
         | genex::views::cast_dynamic<ClassAttributeAst*>) {
      attr->Stage7_AnalyseSemantics(tm, meta);
    }
  }

  return new_cls_sym.get();
}

auto spp::analyse::utils::monomorphization::MakeSupInstance(
  Scope &old_sup_scope, Scope &new_cls_scope, const TypeId args_id,
  ScopeManager const &sm, CompilerMetaData &meta) -> Tup<Scope*, Scope*> {
  spp::utils::stats::Bump(spp::utils::stats::Counter::SupInstancesMade);
  const auto _borrow_guard = MetaGuard(meta);
  meta.AllowBorrowedTypeArgs = true;

  // 1. Clone the template's scope, two levels down: each member function's mock "sup $M ext FunXxx" block, and the
  // function's own scope below it, so each member has a copy under the instantiation, resolving through its bindings;
  // but only the block's own symbols are made its own. Not the members' bodies: the members are functions, each
  // instantiated in its own right by "CreateGnFnScope" when it is called, which analyses its body afresh.
  auto new_sup_scope = CopyTemplateScope(old_sup_scope, 2uz, false);
  auto *const new_sup_scope_ptr = new_sup_scope.get();

  // A "cmp" on a generic "sup" block mangles to "<module>::<sup header>::<name>", the header as the block writes it
  // ("MangleCmpName"), so the block's generic arguments never reach the name, and one written constant is one global
  // however many instantiations name it. The copy above therefore has to be undone for the llvm record specifically, or stage 10 -
  // which only ever walks the template - would give storage to a symbol that "Atom[Bool]::mo_release" never resolves
  // to. Point both symbols at the one record, so the global emitted for the template is the one an instantiation loads.
  for (auto const &scoped_sym : new_sup_scope_ptr->GetAllVarSymbols(true)) {
    if (const auto old_sym = old_sup_scope.FindVarSymbol(FromPtr(scoped_sym->Name.get()), true); old_sym != nullptr) {
      scoped_sym->LlvmInfo = old_sym->LlvmInfo;
    }
  }

  // A method's "$" mock was copied with the block's symbols, so the copy is linked to its own cloned scope, and given
  // the cloned "sup $M ext FunXxx" blocks, which read the function type with this instantiation's bindings.
  for (auto i = 0uz; i < old_sup_scope.Children.size() and i < new_sup_scope_ptr->Children.size(); ++i) {
    auto const &old_child = *old_sup_scope.Children[i];
    auto &new_child = *new_sup_scope_ptr->Children[i];
    if (old_child.LinkedTypeSymbol == nullptr or old_child.LinkedTypeSymbol->Kind != TypeKind::FnMock) { continue; }
    auto *const own = new_sup_scope_ptr->FindTypeSymbol(FromPtr(old_child.LinkedTypeSymbol->Name.get()), true);
    if (own == nullptr or own == old_child.LinkedTypeSymbol.get()) { continue; }
    own->LinkedScope = &new_child;
    new_child.LinkedTypeSymbol = own->SharedFromThis<TypeSymbol>();
    // Its function types are attached on its first read ("Scope::OnSupScopesRead"), as every mock's are.
  }
  for (auto const &child : new_sup_scope_ptr->Children) {
    const auto ext = AstAs<SupPrototypeExtensionAst>(child->AstNode);
    if (ext == nullptr or not ext->Name->IsCompilerGeneratedType()) { continue; }
    if (auto *const mock = child->FindTypeSymbol(FromPtr(ext->Name.get())); mock != nullptr and mock->LinkedScope != nullptr
      and mock->LinkedScope->Parent == new_sup_scope_ptr) {
      sm.Tree().NormalSupBlocks[mock].emplace_back(child.get());
    }
  }

  // 2. Attach the instantiation to the scope tree, beside the template it was cloned from.
  old_sup_scope.Parent->Children.emplace_back(std::move(new_sup_scope));

  // 3. Bind the generic parameters, against the instantiation itself.
  auto tm = sm.NewManagerAt(FromPtr(new_sup_scope_ptr));
  BindInstance(*new_sup_scope_ptr, {args_id}, new_cls_scope, tm, meta);

  // 4. Substitute the bindings into what the clone inherited: the block's "type" aliases and its "cmp" constants.
  for (auto const &scoped_sym : new_sup_scope_ptr->GetAllTypeSymbols(true)) {
    if (scoped_sym->Alias == nullptr) { continue; }
    auto old_type_sub = type_resolution::ReadType(*scoped_sym->Alias->Resolved, ExprSubst::In(*new_sup_scope_ptr));
    const auto old_type_sub_sym = TypeRef::Of(*old_type_sub, *new_sup_scope_ptr).Symbol;

    // Its own description rather than the one it was cloned holding: that one still describes the template, and is
    // shared with it, so substituting into it in place would rewrite the template's own meaning.
    auto substituted = MakeShared<AliasInfo>(*scoped_sym->Alias);
    substituted->Resolved = std::move(old_type_sub);
    substituted->WrittenIn = new_sup_scope_ptr;
    scoped_sym->Alias = std::move(substituted);

    if (old_type_sub_sym != nullptr) {
      // Stamped with what it resolved to here, as the template's target is ("TypeStatementAst::Stage4_ResolveDeclarations").
      auto const &resolved = scoped_sym->Alias->Resolved;
      type_resolution::StampType(*resolved, *old_type_sub_sym);
      scoped_sym->LinkTo(*old_type_sub_sym);
    }
  }
  // The class's own parameters, which a template's "Self" names, are the instance's arguments.
  const auto class_args = scopes::InstanceBindings(TypeRef::ForKindCheck(new_cls_scope));
  ReadVarSymbolTypes(*new_sup_scope_ptr, tm, meta, Nullopt, false, class_args);

  // Create the scope for the new super class type. This will handle recursive sup-scope creation.
  auto super_cls_scope = static_cast<Scope*>(nullptr);
  if (const auto ext_ast = AstAs<SupPrototypeExtensionAst>(old_sup_scope.AstNode); ext_ast != nullptr) {
    // By identity when the super class is closed under the bindings and already made: "Iterable[Str]" for "sup [T]
    // Vec[T] ext Iterable[T]" is found, not spelled and analysed again.
    const auto declared = old_sup_scope.TypeIdOf(*ext_ast->SuperCls);
    const auto read = declared != nullptr ? new_sup_scope_ptr->ReadIn(declared) : nullptr;
    const auto kind = read != nullptr ? scopes::HeaderOf(read).Kind : TypeKey::Tag::Unresolved;
    const auto by_id = scopes::IsClosedTypeId(read) and (kind == TypeKey::Tag::Symbol or kind == TypeKey::Tag::Inst);
    auto *super_cls_sym = by_id ? new_sup_scope_ptr->FindTypeSymbolById(read) : nullptr;

    // Closed but not made yet: made from its identity, which only analyses its arguments ("MakeFromId"), through this
    // walk (instantiating on read is off while sups are attached).
    if (super_cls_sym == nullptr and by_id and kind == TypeKey::Tag::Inst) {
      super_cls_sym = MakeFromId(read, *new_sup_scope_ptr, tm, meta);
    }

    // Otherwise analysed, which makes it: resolved where it was analysed, as a super class naming a generic the
    // instantiation carries is registered with that generic, which the class being attached to has no path to.
    if (super_cls_sym == nullptr) {
      const auto new_fq_super_type = type_resolution::ReadType(*ext_ast->SuperCls, ExprSubst::In(*new_sup_scope_ptr));
      AnalyseSubstitutedType(*new_fq_super_type, tm, meta, true);
      super_cls_sym = TypeRef::Of(*new_fq_super_type, *new_sup_scope_ptr).Symbol;
    }
    super_cls_scope = super_cls_sym != nullptr ? super_cls_sym->LinkedScope : nullptr;
  }

  return {new_sup_scope_ptr, super_cls_scope};
}

auto spp::analyse::utils::monomorphization::FindOrMakeFnInstance(
  FunctionPrototypeAst &fn_proto, Scope const &fn_scope, const TypeId args_id,
  Opt<packs::GivenPack const&> given_pack, ScopeManager &sm,
  CompilerMetaData &meta) -> Tup<FunctionPrototypeAst*, Scope const*> {
  // Filed under what its arguments mean at the call, excluding
  // any restating its own parameter, and with the variadic
  // pack's list; nothing left is the template itself.
  const auto id = CallArgsId(fn_proto, args_id, given_pack, *sm.CurrentScope);
  if (id == nullptr) { return {&fn_proto, &fn_scope}; }

  // If we have already filed a substitution for the parsed
  // args id, return/reuse that cached prototype/scope.
  if (const auto existing = fn_proto.FindGnSubstitution(id); existing != nullptr) {
    return {existing->Proto.get(), existing->OwnedScope.get()};
  }

  // Run the recursion checks to ensure we aren't heading
  // towards an infinite depth or generic expansion in
  // analysis (compiler OOM).
  const auto requested_by = FunctionPrototypeAst::AnalysingGnSubstitution();
  const auto depth = EnforceFnInstantiationBounded(
    fn_proto, FromPtr(requested_by), id);

  // Clone the function prototype's signature (not body),
  // set the non generic pointer, and detach the llvm
  // slot (sets it to nullptr).
  spp::utils::stats::Bump(spp::utils::stats::Counter::FnInstancesMade);
  const auto _borrow_guard = MetaGuard(meta);
  meta.AllowBorrowedTypeArgs = true;
  auto new_fn_proto = fn_proto.CloneSignature();
  new_fn_proto->SetNonGnImpl(fn_proto);
  new_fn_proto->DetachLlvmFnSlot();

  // Create the new function scope for the generic implementation.
  auto new_fn_scope_owned = CreateGnFnScope(fn_scope, id, sm, meta);
  const auto new_fn_scope = new_fn_scope_owned.get();
  auto tm = sm.NewManagerAt(FromPtr(new_fn_scope));
  if (fn_proto.GetAstScope() != nullptr) { new_fn_proto->SetAstScope(*new_fn_scope->Children[0]); }

  // What "Self" is in the instantiation, read once for
  // everything below that retypes by it: what it pins
  // "Self" to (a call's receiver), and what "Self" then
  // means in its scope - the pin, else the owner.
  const auto pin = scopes::FindArgOf(id, 0); // 0 for self
  const auto pinned_self = pin.has_value() and pin->TypeVal != nullptr and pin->TypeVal != scopes::ParamTypeId(0)
    ? sm.CurrentScope->TypeAstOf(pin->TypeVal)
    : nullptr;
  const auto instance_self = new_fn_scope->FindEnclosingSelfType();

  // Drop only the parameters this substitution actually
  // bound: an argument named for each (a positional one's
  // slot is its position, not a parameter).
  new_fn_proto->GnParamGroup->Params |= genex::actions::remove_if([&](auto const &param) {
    return scopes::FindArgOf(id, param->ParamId()).has_value();
  });

  // Get the bindings (generic substitution map) from the
  // call generic args id.
  const auto instance_bindings = scopes::BindingsOfArgs(id);

  // The template's parameters are keyed in its own function
  // scope, which declares its generics and reaches its "sup"
  // block's through its ancestors; one with no scope of its
  // own (an anonymous function) in the scope it was found in.
  auto const &template_scope = fn_proto.GetAstScope() != nullptr
    ? *fn_proto.GetAstScope()
    : fn_scope;

  // Extract the function parameters on the template of the
  // function, and the instance of the function.
  const auto template_fn_params = fn_proto.FnParamGroup->GetNonSelfParams();
  const auto instance_fn_params = new_fn_proto->FnParamGroup->GetNonSelfParams();
  for (auto i = 0uz; i < instance_fn_params.size(); ++i) {
    // For each instance function parameter, get the type on
    // the parameter, and get the id of it under the template
    // scope (ie where this was originally written).
    const auto p = instance_fn_params[i];
    const auto declared = template_scope.TypeIdOf(*template_fn_params[i]->Type.Get());

    // Run the parameter's type's id through the instance
    // bindings, and stamp it onto the new parameter. A pack over
    // a type pack ("..xs: Ts") has a list there, no type: its
    // parameter becomes its elements ("ExpandClosedPack"), typed
    // from the call, or stays open, typed as its tuple.
    const auto substituted = declared != nullptr ? scopes::SubstituteTypeId(declared, instance_bindings) : nullptr;
    if (scopes::IsPackTypeId(substituted)) { continue; }
    p->Type.Instantiate(type_resolution::ReadType(*p->Type.Get(), ExprSubst::In(*new_fn_scope)), substituted);
    p->Type.Analyse(tm, meta);

    // The default is checked against the substituted type,
    // so it is rebuilt from what was written, in the same
    // terms.
    const auto opt = p->To<FunctionParameterOptionalAst>();
    if (opt != nullptr) {
      opt->DefaultVal = AstClone(opt->DefaultVal->ReadExpr(ExprSubst::In(*new_fn_scope)));
    }
  }

  // The parameters' symbols are what the signature now says. Then a parameter whose type is now "Void" is no
  // parameter of the instantiation; its symbol stays, as the body still names it.
  TypeParamSymbolsFromSignature(*new_fn_proto, fn_proto, pinned_self, given_pack, tm, meta);
  ExpandClosedPack(*new_fn_proto, given_pack, tm, meta);
  new_fn_proto->FnParamGroup->RemoveVoidParams(*new_fn_scope);

  auto &ret_type = new_fn_proto->ReturnType;
  ret_type.Instantiate(
    type_resolution::ReadType(*ret_type.Get(), ExprSubst::In(*new_fn_scope)),
    scopes::SubstituteTypeId(template_scope.TypeIdOf(*fn_proto.ReturnType.Get()), instance_bindings));
  ret_type.Analyse(tm, meta);

  // Check the new return type isn't a borrow type.
  common_errors::RequireNotBorrowed(
    *ret_type.Get(), *ret_type.Written, "substituted function return type", tm);

  const auto is_concrete = ComputeIsConcrete(id, *new_fn_proto, FromPtr(instance_self.get()), tm, meta);

  // File the substitution against the base function, built but
  // not required: nothing is filed until the whole signature has
  // been substituted, so a failure part way leaves no trace.
  auto &sub = fn_proto.AddGnSubstitution(FunctionPrototypeAst::GenericSubstitution{
    .OwnedScope = std::move(new_fn_scope_owned),
    .Proto = std::move(new_fn_proto),
    .IsConcrete = is_concrete,
    .IsBodyAnalysed = false,
    .ArgsId = id,
    .IsRequired = false,
    .RequestedBy = requested_by,
    .Depth = depth
  });
  return {sub.Proto.get(), new_fn_scope};
}

auto spp::analyse::utils::monomorphization::RequireFnInstance(
  FunctionPrototypeAst &fn_proto,
  Scope const &fn_scope,
  const TypeId args_id,
  ScopeManager &sm,
  CompilerMetaData &meta,
  Opt<asts::Ast const&> at)
  -> FunctionPrototypeAst* {
  // The arguments arrive already named - they are read off a
  // "sup" block that has bound them - so there is nothing here
  // for inference to do, and the substitution itself is the
  // whole of what a call site would reach.
  const auto instance = get<0>(FindOrMakeFnInstance(
    fn_proto, fn_scope, args_id, Nullopt, sm, meta));
  instance->RequireGnSubstitution(at);
  return instance;
}

auto spp::analyse::utils::monomorphization::FindRequiredFnInstance(
  FunctionPrototypeAst &fn_proto,
  const TypeId args_id)
  -> FunctionPrototypeAst* {
  // Nothing to substitute means the template is the only prototype there is, exactly as
  // "FindOrMakeFnInstance" decides it.
  const auto id = CallArgsId(fn_proto, args_id, Nullopt, Nullopt);
  if (id == nullptr) { return &fn_proto; }
  auto const *const sub = fn_proto.FindGnSubstitution(id);
  return sub != nullptr and sub->IsRequired ? sub->Proto.get() : nullptr;
}

auto spp::analyse::utils::monomorphization::EnqueueInstantiation(
  FunctionPrototypeAst &fn_template) -> void {
  // A template already waiting is left where it is: draining
  // one re-reads its substitution list from scratch, so a
  // single entry covers however many instantiations were
  // registered against it in the meantime.
  if (not _Queued.insert(&fn_template).second) { return; }
  _Pending.emplace_back(&fn_template);
}

auto spp::analyse::utils::monomorphization::ClearInstantiations() -> void {
  _Pending.clear();
  _Queued.clear();
  _Cursor = 0uz;
}
