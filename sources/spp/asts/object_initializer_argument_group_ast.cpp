module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.object_initializer_argument_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.default_values;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.generic_inference;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.analyse.utils.visibility_utils;
import spp.asts.class_attribute_ast;
import spp.asts.class_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_keyword_ast;
import spp.asts.object_initializer_argument_shorthand_ast;
import spp.asts.object_initializer_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::analyse::scopes, IsClosedTypeId);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The attributes of a class, as "type_members::GetAllAttrs" lists them.
  using AttrList = Vec<Tup<Shared<IdentifierAst>, TypeRef, Scope*>>;

  /// At most one "..other", and each other argument names an attribute, once.
  static auto CheckArgNames(
    ObjectInitializerArgumentGroupAst &group, AttrList const &attrs, ScopeManager &sm) -> void;

  /// The generic arguments written on the type "init_type", which names "cls_sym",
  /// by the parameters they bind; none when none are written. An attribute typed
  /// by a parameter is only known through them: "a: T" in "MyType[T=Str]" is
  /// "Str", but in "MyType(..)" it is whatever the arguments infer.
  static auto WrittenBindings(
    TypeAst const &init_type, TypeSymbol const &cls_sym, ScopeManager &sm, CompilerMetaData &meta) -> Opt<GenericSubst>;

  /// The type the attribute "name" gives its argument, with "bindings" applied
  /// ("Opt[T]" is "Opt[Str]"). None for a name two base classes share, or a type
  /// still generic, which depends on the argument itself: except that a literal
  /// (not "is_call") can take one in the terms of the function around it
  /// ("G[T=T](a=[None, Some(val=t)])").
  static auto ExpectedArgType(
    IdentifierAst const &name, bool is_call, AttrList const &attrs, Opt<GenericSubst> const &bindings,
    Scope const &scope) -> Opt<TypeRef>;
}

auto spp::asts::CheckArgNames(
  ObjectInitializerArgumentGroupAst &group, AttrList const &attrs, ScopeManager &sm) -> void {
  IMPORT_UTILS;

  // Check there is at most 1 autofill argument.
  const auto af_args = group.GetShorthandArgs()
    | genex::views::filter([](auto const &x) { return x->TokEllipsis != nullptr; })
    | genex::to<Vec>();

  RaiseIf<SppObjectInitializerMultipleAutofillArgumentsError>(
    af_args.size() > 1,
    ERR_ARGS(*af_args[0], *af_args[1]));

  // Ensure there are no duplicate member names. This needs to
  // be done before semantic analysis as other ASTs might try
  // reading a duplicate attribute before an error is raised.
  const auto duplicates = group.GetKeywordArgs()
    | genex::views::transform([](auto const &x) { return x->Name; })
    | genex::to<Vec>()
    | genex::views::duplicates({}, genex::meta::deref)
    | genex::to<Vec>();

  RaiseIf<SppIdentifierDuplicateError>(
    not duplicates.empty(),
    ERR_ARGS(*duplicates[0], *duplicates[1], "keyword object initializer argument"));

  // Check there are no invalidly named arguments.
  auto arg_names = group.GetNonAutoFillArgs()
    | genex::views::transform([](auto const &x) { return x->Name.get(); })
    | genex::views::filter([](auto const *x) { return x != nullptr; }) // Filter bad unnamed args checked after.
    | genex::to<Vec>();

  const auto attr_names = attrs
    | genex::views::tuple_nth<0>
    | genex::to<Vec>();
  const auto invalid_args = arg_names
    | genex::views::not_in(attr_names, genex::meta::deref, genex::meta::deref)
    | genex::to<Vec>();

  RaiseIf<SppArgumentNameInvalidError>(
    not invalid_args.empty(),
    ERR_ARGS(*group.InitType, "attribute", *invalid_args[0], "object initializer argument"));
}

auto spp::asts::WrittenBindings(
  TypeAst const &init_type, TypeSymbol const &cls_sym, ScopeManager &sm, CompilerMetaData &meta) -> Opt<GenericSubst> {
  auto const &written = init_type.LastTypePart()->GnArgGroup;
  auto const *const params = cls_sym.GnParams();
  if (params == nullptr or written == nullptr or written->Args.empty()) { return Nullopt; }

  // Analysed before they are keyed, so a written "Str" is the
  // instance with its defaults ("Str[GlobalAlloc]").
  const auto args = analyse::utils::generic_inference::NamedGnArgs(
    *written, *params, FromPtr(cls_sym.LinkedScope), init_type, sm, meta);
  args->Stage7_AnalyseSemantics(sm, meta);
  return BindArgs(*params, args->Args, *sm.CurrentScope);
}

auto spp::asts::ExpectedArgType(
  IdentifierAst const &name, const bool is_call, AttrList const &attrs, Opt<GenericSubst> const &bindings,
  Scope const &scope) -> Opt<TypeRef> {
  const auto matching = analyse::utils::type_members::AttrIndicesOf(attrs, name);
  if (matching.size() != 1) { return Nullopt; }
  auto const &declared = spp::get<1>(attrs[matching[0]]);
  if (declared.Symbol == nullptr) { return Nullopt; }

  if (bindings.has_value() and declared.Id != nullptr) {
    const auto read = declared.Substitute(*bindings, scope, TypeRef::OnMissing::Make);
    if (read.Symbol != nullptr and (not is_call or IsClosedTypeId(read.Id))) { return read; }
  }
  if (declared.Symbol->IsGn() or not (is_call or IsClosedTypeId(declared.Id))) { return Nullopt; }
  return declared;
}

SPP_MOD_BEGIN
auto spp::asts::ObjectInitializerArgumentGroupAst::NewEmpty() -> Unique<ObjectInitializerArgumentGroupAst> {
  // Factory for an empty object initializer group.
  return MakeUnique<ObjectInitializerArgumentGroupAst>(
    nullptr, decltype(Args)(), nullptr);
}

spp::asts::ObjectInitializerArgumentGroupAst::ObjectInitializerArgumentGroupAst(
  decltype(TokL) &&tok_l,
  decltype(Args) &&args,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Args(std::move(args)),
  TokR(std::move(tok_r)) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokL, SppTokenType::TK_LEFT_PARENTHESIS, "(");
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->TokR, SppTokenType::TK_RIGHT_PARENTHESIS, ")");
}

spp::asts::ObjectInitializerArgumentGroupAst::~ObjectInitializerArgumentGroupAst() = default;

auto spp::asts::ObjectInitializerArgumentGroupAst::PosStart() const -> std::size_t {
  // Use the "{" token.
  return TokL->PosStart();
}

auto spp::asts::ObjectInitializerArgumentGroupAst::PosEnd() const -> std::size_t {
  // Use the "}" token.
  return TokR->PosEnd();
}

auto spp::asts::ObjectInitializerArgumentGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<ObjectInitializerArgumentGroupAst>(
    AstClone(TokL),
    AstCloneVec(Args),
    AstClone(TokR));
  return ast;
}

auto spp::asts::ObjectInitializerArgumentGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokL);
  SPP_STRING_EXTEND(Args, ", ");
  SPP_STRING_APPEND(TokR);
  SPP_STRING_END;
}

auto spp::asts::ObjectInitializerArgumentGroupAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // The attributes of the class named, an alias's those of its target, in terms
  // of the parameters of what is named ("a: Arr[A, 2]" for "type P[A] = Box[Arr[A, 2]]").
  auto &cls_sym = *sm.CurrentScope->FindHeadSymbol(*InitType);
  const auto attrs = type_members::GetAllAttrs(*TypeRef::Of(cls_sym, *sm.CurrentScope).Symbol);

  // Use the hook to record information for the resolution and
  // completion plugin.
  lsp::resolution_index::RecordObjectInitializerArguments(
    GetKeywordArgs(), attrs, sm, meta);

  CheckArgNames(*this, attrs, sm);
  const auto bindings = WrittenBindings(*InitType, cls_sym, sm, meta);

  // Analyse the arguments in the group. An overloaded call is
  // resolved against its attribute's type, and an array or tuple
  // literal types its elements by it. What the object goes into
  // is no target of theirs.
  for (auto const &arg : Args) {
    const auto _meta_guard = MetaGuard(meta);
    meta.AssignmentTargetType = nullptr;
    const auto is_call = IsFuncCall(*arg->Val);
    const auto takes_type = is_call or expr_utils::HasSlottedElements(*arg->Val);
    if (takes_type and arg->To<ObjectInitializerArgumentKeywordAst>() != nullptr) {
      const auto expected = ExpectedArgType(*arg->Name, is_call, attrs, bindings, *sm.CurrentScope);
      if (is_call) {
        meta.ReturnTypeOverloadResolverType = expected.has_value() ? MakeShared<TypeRef>(*expected) : nullptr;
      }
      else if (expected.has_value()) { meta.AssignmentTargetType = expected->ViewIn(*sm.CurrentScope); }
    }
    arg->Stage7_AnalyseSemantics(sm, meta);
  }
}

auto spp::asts::ObjectInitializerArgumentGroupAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Remove any compiler generated args for re-analysis (generically).
  Args |= genex::actions::remove_if([](auto const &x) { return x->IsCompilerGenerated; });

  // Get the attributes on the type and supertypes: an alias's are its target's,
  // read here ("type In = Bx[Q]" in an instance of its block).
  const auto cls_sym = TypeRef::Of(*InitType, *sm.CurrentScope).Symbol;
  const auto all_attrs = type_members::GetAllAttrs(*cls_sym);

  // Type check the non-autofill arguments against the class attributes.
  for (auto const &arg : GetNonAutoFillArgs()) {
    // The attribute the argument names, by its position in "all_attrs", which codegen places it by ("AttrIndex"); stage
    // 6 has rejected a name that is no attribute. Each attribute is shown from the class that declares it, which can
    // be in another file than the initializer. One read back from an identity has its position already, as the name may
    // be shared there.
    const auto matching = not IsWritten and arg->AttrIndex.has_value()
      ? Vec<std::size_t>{*arg->AttrIndex}
      : type_members::AttrIndicesOf(all_attrs, *arg->Name);
    RaiseIf<SppAmbiguousMemberAccessError>(
      matching.size() > 1,
      ERR_ARGS(*spp::get<0>(all_attrs[matching[0]]), *spp::get<0>(all_attrs[matching[1]]), *this));
    arg->AttrIndex = matching[0];
    auto const &[attr, attr_ref, attr_scope] = all_attrs[matching[0]];

    // Enforce visibility on the field being initialized.
    if (IsWritten) {
      const auto scope = cls_sym->LinkedScope->NonGnScope;
      const auto sym = scope->FindVarSymbol(FromPtr(arg->Name.get()), true);
      visibility_utils::CheckTypeMemberVisibility(*sym, *arg->Name, *scope, sm, meta);
    }

    const auto attr_type = attr_ref.AstIn(*attr_scope);
    auto arg_type = [&] {
      const auto _meta_guard = MetaGuard(meta);
      meta.AssignmentTargetType = attr_type;
      return arg->InferType(sm, meta);
    }();

    const auto arg_ref = TypeRef::Of(*arg_type, *sm.CurrentScope);
    RaiseIf<SppTypeMismatchError>(
      not type_compare::Assignable(attr_ref, arg_ref, *attr_scope, *sm.CurrentScope),
      ERR_ARGS(*attr, *attr_type, *arg, *arg_type));

    // A function named as the value stands for the overload the
    // attribute's type asks for.
    fn_values::InstantiateFnValue(
      arg_ref, attr_ref, sm, meta);
  }

  // Type check the default argument (if it exists).
  const auto af_arg = GetAutoFillArg();
  if (af_arg != nullptr) {
    if (not type_compare::Assignable(
      af_arg->Val->InferTypeRef(sm, meta), TypeRef::Of(*InitType, *sm.CurrentScope),
      *sm.CurrentScope, *sm.CurrentScope)) {
      // Todo: pass a "meta.SourceObjectInitType" or just pass a "meta.ObjectInit"
      const auto af_arg_type = af_arg->Val->InferType(sm, meta);
      Raise<SppTypeMismatchError>(ERR_ARGS(*InitType, *InitType, *af_arg, *af_arg_type));
    }
  }

  // Generate an argument for every attribute the user didn't pass.
  const auto given_names = GetNonAutoFillArgs()
    | genex::views::transform([](auto const &x) { return x->Name; })
    | genex::to<Vec>();

  for (auto i = 0uz; i < all_attrs.size(); ++i) {
    auto const &[attr_name, attr_ref, attr_parent_scope] = all_attrs[i];

    // A name two base classes each declare is generated once per
    // base, each argument filling its own ("AttrIndex"): writing
    // it is ambiguous, so neither was given.
    if (genex::any_of(given_names, [&attr_name](auto const &x) { return *x == *attr_name; })) { continue; }

    const auto attr_ast = type_members::AttrAstOf(
      *attr_parent_scope, *attr_name);
    auto val = Unique<ExpressionAst>();
    auto val_scope = static_cast<Scope*>(nullptr);

    if (af_arg != nullptr) {
      // Get the attribute from the autofill argument => "..other"
      // becomes "attr=other.attr".
      auto member = MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(nullptr, attr_name);
      val = MakeUnique<PostfixExpressionAst>(AstClone(af_arg->Val), std::move(member));
      val_scope = sm.CurrentScope;
    }
    else if (attr_ast->DefaultVal != nullptr) {
      // If the attribute provides a default value, use it there.
      // This then loads to codegen later.
      val = default_values::AnalyseDefault(*attr_ast->DefaultVal, *cls_sym->LinkedScope, sm, meta);
    }
    else {
      // Otherwise default initialize the attribute with an empty
      // object initializer over its type.
      val = MakeUnique<ObjectInitializerAst>(
        attr_ref.AstIn(*attr_parent_scope)->WithSourceSpanOf(*attr_ast->Type.Written), nullptr);
      val_scope = attr_parent_scope;
      // Whilst this seems like it should be current scope, the
      // type is FQ and we need error reporting
    }

    // Analysed where it is read, on a manager of its own there,
    // so a raised error leaves this one where it was.
    if (val_scope != nullptr) {
      auto tm = sm.NewManagerAt(FromPtr(val_scope));
      WRAP_ERROR(val->Stage7_AnalyseSemantics(tm, meta));
    }

    // Add the compiler generated argument.
    auto arg = MakeUnique<ObjectInitializerArgumentKeywordAst>(attr_name, nullptr, std::move(val));
    arg->IsCompilerGenerated = true;
    arg->AttrIndex = i;
    Args.emplace_back(std::move(arg));
  }

  // The autofill argument has been expanded into one argument per
  // attribute, so it isn't needed any more.
  if (af_arg != nullptr) {
    Args |= genex::actions::remove_if([af_arg](auto const &x) { return x.get() == af_arg; });
  }
}

auto spp::asts::ObjectInitializerArgumentGroupAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the memory of the arguments.
  for (auto const &arg : Args) { arg->Stage8_CheckMemory(sm, meta); }
}

auto spp::asts::ObjectInitializerArgumentGroupAst::GetAutoFillArg() -> ObjectInitializerArgumentShorthandAst* {
  // Get the first shorthand argument tagged with the ".." token.
  const auto filtered = Args
    | genex::views::ptr
    | genex::views::cast_dynamic<ObjectInitializerArgumentShorthandAst*>
    | genex::views::filter([](auto const &x) { return x != nullptr and x->TokEllipsis != nullptr; })
    | genex::to<Vec>();
  return filtered.empty() ? nullptr : filtered[0];
}

auto spp::asts::ObjectInitializerArgumentGroupAst::GetNonAutoFillArgs() -> Vec<ObjectInitializerArgumentAst*> {
  // Get the first shorthand argument tagged with the ".." token.
  return Args
    | genex::views::ptr
    | genex::views::remove(GetAutoFillArg())
    | genex::to<Vec>();
}

auto spp::asts::ObjectInitializerArgumentGroupAst::GetShorthandArgs() -> Vec<ObjectInitializerArgumentShorthandAst*> {
  // Get all shorthand arguments tagged with the ".." token.
  return Args
    | genex::views::ptr
    | genex::views::cast_dynamic<ObjectInitializerArgumentShorthandAst*>
    | genex::to<Vec>();
}

auto spp::asts::ObjectInitializerArgumentGroupAst::GetKeywordArgs() -> Vec<ObjectInitializerArgumentKeywordAst*> {
  // Get all keyword arguments.
  return Args
    | genex::views::ptr
    | genex::views::cast_dynamic<ObjectInitializerArgumentKeywordAst*>
    | genex::to<Vec>();
}

SPP_MOD_END
