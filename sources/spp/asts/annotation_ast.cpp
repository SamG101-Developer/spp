module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>
#include <spp/parse/macros.hpp>

module spp.asts.annotation_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.sup_blocks;
import spp.asts.class_prototype_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.module_prototype_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_function_call_ast;
import spp.asts.string_literal_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
import spp.asts.use_statement_ast;
import spp.asts.use_statement_variable_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.visibility_enabled_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.visibility;
import spp.codegen.llvm_abi;
import spp.lex.lexer;
import spp.parse.parser_spp;
import spp.utils.strings;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, Abi);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  using namespace spp::asts::utils;
  using namespace spp::analyse::utils;

  /// The visibility an annotation gives its ast, or "Nullopt" if it gives none.
  /// The visibility builtins cast 1-to-1 to the visibility enum, and an "ffi"
  /// function or class, or a unit test, is public.
  static auto _VisibilityOf(
    annotation_utils::BuiltinAnnotation builtin) -> Opt<Visibility>;
}

/// [CHECKED]
auto spp::asts::_VisibilityOf(
  const annotation_utils::BuiltinAnnotation builtin) -> Opt<Visibility> {
  // An "ffi" function or class is public, as it is what C names, or holds. A
  // unit test is public so a single mock file can pull all the tests out.
  using A = annotation_utils::BuiltinAnnotation;
  if (builtin == A::kFfi or builtin == A::kTest) { return Visibility::kPublic; }

  // The visibility builtins share Visibility's values.
  if (builtin < A::kPublic or builtin > A::kPrivate) { return Nullopt; }
  return static_cast<Visibility>(std::to_underlying(builtin));
}

SPP_MOD_BEGIN
/// [CHECKED]
spp::asts::AnnotationAst::AnnotationAst(
  decltype(TokExclamationMark) &&tok_exclamation_mark,
  decltype(Name) &&name,
  decltype(GnArgGroup) &&gn_arg_group,
  decltype(FnArgGroup) &&fn_arg_group) :
  TokExclamationMark(std::move(tok_exclamation_mark)),
  Name(std::move(name)),
  GnArgGroup(std::move(gn_arg_group)),
  FnArgGroup(std::move(fn_arg_group)),
  _Target(nullptr) {
  // Default the two optional argument groups.
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnArgGroup);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->FnArgGroup);
}

/// [CHECKED]
spp::asts::AnnotationAst::~AnnotationAst() = default;

/// [CHECKED]
auto spp::asts::AnnotationAst::PosStart() const -> std::size_t {
  // Use the "!" token.
  return TokExclamationMark->PosStart();
}

/// [CHECKED]
auto spp::asts::AnnotationAst::PosEnd() const -> std::size_t {
  // Use the "name" token.
  return Name->PosEnd();
}

/// [CHECKED]
auto spp::asts::AnnotationAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<AnnotationAst>(
    AstClone(TokExclamationMark),
    AstClone(Name),
    AstClone(GnArgGroup),
    AstClone(FnArgGroup));
  ast->Builtin = Builtin;
  ast->_Ctx = _Ctx;
  ast->_Scope = _Scope;
  ast->_Target = _Target;
  ast->_BuiltinResolved = _BuiltinResolved;
  return ast;
}

/// [CHECKED]
auto spp::asts::AnnotationAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokExclamationMark);
  SPP_STRING_APPEND(Name);
  SPP_STRING_APPEND(GnArgGroup);
  SPP_STRING_APPEND(FnArgGroup);
  SPP_STRING_END;
}

/// [CHECKED]
auto spp::asts::AnnotationAst::operator==(
  AnnotationAst const &that) const -> bool {
  // Annotation equality is based on the name.
  return *Name == *that.Name;
}

/// [CHECKED]
auto spp::asts::AnnotationAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Default AST processing (sets context).
  Ast::Stage1_PreProcess(ctx);
}

/// [CHECKED]
auto spp::asts::AnnotationAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Default AST processing (sets scope).
  Ast::Stage2_GenTopLvlScopes(sm, meta);
}

/// [CHECKED]
auto spp::asts::AnnotationAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &) -> void {
  IMPORT_UTILS;
  // Get the fully qualified name of the annotation, to bypass "use"-imports
  // annotations. Needed to check if we are currently analysing a "!annotation"
  // annotation.
  if (not _ResolveBuiltin(sm)) { return; }
  const auto func_ctx = _Ctx->To<FunctionPrototypeAst>();

  // Early-apply the visibility annotations as some stage 5 mechanics need it in
  // asts that can have visibility.
  _ApplyVisibility();

  // If this is a "!annotation" annotation, check that it is a valid target
  // (unique for this ast), as a cmp function, so future steps can read off it
  // properly. Root of all annotations.
  if (Builtin == annotation_utils::BuiltinAnnotation::kAnnotation) {
    RaiseIf<SppAnnotationTargetNotACmpFunctionError>(
      not(func_ctx and func_ctx->TokCmp),
      ERR_ARGS(*this, *_Ctx));
    func_ctx->MarkAsAnnotation(*this);
  }
}

/// [CHECKED]
auto spp::asts::AnnotationAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Analyse the target identifier to ensure that it is valid (the "()" call is
  // held apart, in "FnArgGroup").
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.IgnoreAccessModifierViolations = true;
    Name->Stage7_AnalyseSemantics(sm, meta);
  }

  // Resolved in stage 4, unless its function was not found yet. Todo: Work out
  // why this might be so we can simplify.
  if (not _BuiltinResolved) { _ResolveBuiltin(sm); }

  // For the known builtin annotations, they will attempt to modify their
  // contextual objects if possible, for required behaviour like virtual and
  // abstract tags on function prototypes. If the context is incorrect, nothing
  // happens, and a later stage will pick up the error.
  _ApplyVisibility();
  if (const auto fun_ctx = _Ctx->To<FunctionPrototypeAst>()) {
    _MarkFun(*fun_ctx);
  }
  if (const auto cls_ctx = _Ctx->To<ClassPrototypeAst>()) {
    _MarkCls(*cls_ctx, *sm.CurrentScope->FindHeadSymbol(*cls_ctx->Name));
  }
}

auto spp::asts::AnnotationAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Todo: Validate "Void" return type on annotation + test.

  // A "use" takes no annotation but "!cfg", which decides whether it is
  // compiled at all. They are moved onto the "type" or "cmp" statement it is
  // converted to, but keep the "use" as their context, so the statement they
  // were written on is the one checked, not the conversion.
  if (not _BuiltinResolved) { _ResolveBuiltin(sm); }
  RaiseIf<SppAnnotationOnUseStatementError>(
    Builtin != annotation_utils::BuiltinAnnotation::kCfg and
    (_Ctx->To<UseStatementAst>() != nullptr or _Ctx->To<UseStatementVariableAst>() != nullptr),
    ERR_ARGS(*this, *_Ctx));

  // Convert the target into a function call to ensure it exists a function
  // (previous checks were just for the identifier part).
  auto [op, op_ptr] = MakeUniqueAndRaw<
    PostfixExpressionOperatorFunctionCallAst>(
    std::move(GnArgGroup), std::move(FnArgGroup), nullptr);
  op->Source.OriginalExpr = this;
  const auto pf = MakeUnique<PostfixExpressionAst>(
    AstClone(Name), std::move(op));
  pf->Stage7_AnalyseSemantics(sm, meta);

  // Restore the function and generic arguments off of the transformed function
  // call.
  GnArgGroup = std::move(op_ptr->GnArgGroup);
  FnArgGroup = std::move(op_ptr->FnArgGroup);

  // Check the target function is an annotation (via the "!annotation"
  // annotation). The target function is shown from its own scope, which can be
  // another file than the annotation.
  const auto overload = op_ptr->ResolvedProto();
  RaiseIf<SppAnnotationTargetNotAnAnnotationError>(
    not overload->GetAnnotationInfo(),
    ERR_ARGS(*this, *overload));

  // Stamp the overload as the "target" of this annotation. Run the checks on
  // the target of the annotation vs the allowlist for it.
  _Target = overload;
  _CheckTarget(sm, meta);
}

/// [CHECKED]
auto spp::asts::AnnotationAst::ConvName() const -> Str {
  // Get the internal conv name arg, and cast it to a string literal, and
  // extract the string inside the literal. This is fine, as its "_ConvNameArg"
  // that needs to be more robust.
  const auto arg = _ConvNameArg();
  const auto literal = arg != nullptr ? arg->To<StringLiteralAst>() : nullptr;
  return literal != nullptr ? literal->CppVal() : Str();
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_CheckTarget(
  ScopeManager const &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using annotation_utils::AnnotationInfo;

  // Load up different asts casts that an annotation may apply to. These can
  // receive the property fine-tune updates based on the annotation.
  const auto annotation_info = _Target->GetAnnotationInfo();
  const auto outer_mod_ctx = _Ctx->GetAstCtx()->To<ModulePrototypeAst>();
  const auto outer_sup_ctx = _Ctx->GetAstCtx()->To<SupPrototypeFunctionsAst>();
  const auto outer_ext_ctx = _Ctx->GetAstCtx()->To<SupPrototypeExtensionAst>();

  // The mask is a constant of the definition, so it is worked out once and
  // stamped onto this ast.
  const auto allowed_ctx = annotation_info->AllowedMask.has_value() ? *annotation_info->AllowedMask : [&] {
    const auto scope_name = INJECT_CODE("std::annotations", ParseExpression);
    const auto scope = const_cast<Scope*>(sm.CurrentScope->FindNsScope(*scope_name));
    auto tm = sm.NewManagerAt(FromPtr(scope));

    // The mask is constants combined by "|", which its key folds without
    // calling anything ("FoldCompValues").
    auto const &mask = *annotation_info->Definition->FnArgGroup->At("target")->Val;
    if (const auto folded = scope->FoldedCompAstOf(mask); folded != nullptr) {
      return folded->As<IntegerLiteralAst>()->CppVal<std::uint64_t>();
    }

    // Get the "target" argument and evaluate it, running any comptime logic,
    // and returning the evaluation result.
    const auto _meta_guard = MetaGuard(meta);
    annotation_info->Definition->FnArgGroup->At("target")->Val->Stage7_AnalyseSemantics(tm, meta);
    annotation_info->Definition->FnArgGroup->At("target")->Val->EvaluateCompTime(tm, meta);
    const auto result = std::move(meta.CompTimeResult);
    return result->To<IntegerLiteralAst>()->CppVal<std::uint64_t>();
  }();
  annotation_info->AllowedMask = allowed_ctx;

  const auto target = annotation_info->Definition->FnArgGroup->At("target");

  // Error for incompatible asts when classes are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<ClassPrototypeAst>() and not(allowed_ctx & AnnotationInfo::kClassContext),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when free functions are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_mod_ctx and not(allowed_ctx & AnnotationInfo::kFunctionCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when methods are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_sup_ctx and not(allowed_ctx & AnnotationInfo::kMethodCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when overriding methods are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_ext_ctx and not(allowed_ctx & AnnotationInfo::kExtensionContext),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when type statements are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<TypeStatementAst>() and not(allowed_ctx & AnnotationInfo::kTypeStmtCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when cmp statements are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<CmpStatementAst>() and not(allowed_ctx & AnnotationInfo::kCmpStmtCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when sup blocks are not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    sup_blocks::IsSupBlock(FromPtr(_Ctx)) and not(allowed_ctx & AnnotationInfo::kSupCtx),
    ERR_ARGS(*_Ctx, *this, *target));
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_ResolveBuiltin(ScopeManager const &sm) -> bool {
  // Use the outermost searcher to backtrack the namespace for the correct scope
  // of the annotation name, to get the symbol. For "std::annotations::public",
  // the "public" symbol is found in scopes "std" -> "annotations".
  const auto sym = sm.CurrentScope->FindVarSymbolOutermost(*Name).first;
  if (sym == nullptr) { return false; }

  // Parse the symbols name into the annotation util that gets the fixed enum
  // value for it, writing it into the class field. Cached for all stages.
  Builtin = analyse::utils::annotation_utils::BuiltinAnnotationOf(
    sym->FqName()->ToString());
  _BuiltinResolved = true;
  return true;
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_ApplyVisibility() -> void {
  // Only the asts that hold a visibility take one.
  if (const auto vis = _VisibilityOf(Builtin)) {
    if (const auto vis_ctx = _Ctx->To<mixins::VisibilityAst>()) {
      vis_ctx->Visibility = {*vis, this};
    }
  }
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_MarkFun(FunctionPrototypeAst &fun) -> void {
  using A = annotation_utils::BuiltinAnnotation;
  switch (Builtin) {
    // Set the "builtin" flag on the function prototype.
    case A::kIntrinsic:
      fun.BuiltinAnnotation = this;
      break;

    // Set the virtual flag on the function prototype.
    case A::kVirtualMethod:
      fun.VirtualAnnotation = this;
      break;

    // Set the annotation flag on the function prototype.
    case A::kAbstractMethod:
      fun.AbstractAnnotation = this;
      break;

    // Set the test annotation on the function prototype.
    case A::kTest:
      fun.TestAnnotation = this;
      break;

    // Set the fii annotation and mark the abi as "C" ("!conv" can override).
    case A::kFfi:
      fun.FfiAnnotation = this;
      fun.DeclaredAbi = &codegen::GetCAbi();
      break;

    // Set the conv annotation and mark the abi from the argument.
    case A::kConv:
      fun.ConvAnnotation = this;
      fun.DeclaredAbi = _NamedAbi();
      break;

    // Set the inline level on the function prototype for codegen.
    case A::kLlvmInline:
    case A::kLlvmAlwaysInline:
    case A::kLlvmNoInline:
      fun.InlineAnnotation = this;
      break;

    // Set the temperature on the function prototype for codegen.
    case A::kLlvmHot:
    case A::kLlvmCold:
      fun.TemperatureAnnotation = this;
      break;

    // Everything else, like cfg and version, have no behaviour at this stage.
    default: break;
  }
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_MarkCls(
  ClassPrototypeAst &cls, TypeSymbol &cls_sym) -> void {
  // Markers go on the class symbol because the marker block gets inherited by
  // generic instantiations, and is a core pillar of the type system.
  using A = annotation_utils::BuiltinAnnotation;
  switch (Builtin) {
    // Set the fii annotation and mark the abi as "C" ("!conv" can override).
    case A::kFfi:
      cls.FfiAnnotation = this;
      cls_sym.Markers.DeclaredAbi = &codegen::GetCAbi();
      break;

    // Set the conv annotation and mark the abi from the argument.
    case A::kConv:
      cls.ConvAnnotation = this;
      cls_sym.Markers.DeclaredAbi = _NamedAbi();
      break;

    // Set the zero-type annotation. Todo: does this have an attr count check?
    case A::kZeroType:
      cls.ZeroTypeAnnotation = this;
      cls_sym.Markers.ZeroType = true;
      break;

    // Set the thread-hazard annotation, so neither it nor anything holding one
    // may cross a thread boundary.
    case A::kThreadHazard:
      cls_sym.Markers.ThreadHazard = true;
      break;

    // Set the must-use annotation, meaning as a value is must be consumed, and
    // not left to auto destruct; optional and result types use this.
    case A::kMustUse:
      cls_sym.Markers.MustUse = true;
      break;

    // Set the smart-pointer annotation, so one "T" behind one "NonNull[T]"
    // (checked in stage 7),means "P[Label]" coerces into "P[dyn W]" and
    // "P[dyn W]" carries the vtable.
    case A::kSmartPointer:
      cls.SmartPointerAnnotation = this;
      cls_sym.Markers.SmartPointer = true;
      break;

    // Function-only, visibility (applied apart) and the other annotations.
    default:
      break;
  }
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_ConvNameArg() const -> ExpressionAst const* {
  // For "!conv" annotations, pull out the name argument, via either the keyword
  // or position. Nullptr for no-args. This is only called for "!conv"
  // annotations. Otherwise, nullptr. Todo: This might need to be more robust /
  // future proofed.
  const auto keyword = FnArgGroup->At("name");
  const auto arg = keyword != nullptr
    ? keyword
    : FnArgGroup->Args.empty()
    ? nullptr
    : FnArgGroup->Args.front().get();

  // Pull the value off of the argument. Keep it in the expression ast form.
  return arg != nullptr ? arg->Val.get() : nullptr;
}

/// [CHECKED]
auto spp::asts::AnnotationAst::_NamedAbi() const -> Abi const* {
  IMPORT_UTILS;
  using namespace spp::utils::strings;

  // Get the potentially existing "name=" argument for the "!conv" annotation
  // should this be a "!conv" annotation; return early if not.
  const auto arg = _ConvNameArg();
  if (arg == nullptr) { return nullptr; }

  // Check we have a string here (standard analysis would pick it up but the
  // check is needed here for the subsequent logic. Todo: Once enums are ready,
  // this will be an enum value, not a string.
  const auto literal = arg->To<StringLiteralAst>();
  RaiseIf<SppIdentifierUnknownError>(
    literal == nullptr,
    ERR_ARGS(*arg, "convention (a string literal)"));

  // Check the provided string is valid (can be found in the supported ABI
  // registry. Todo: With enums, this will be automatically valid (following
  // code won't be needed.
  const auto name = literal->CppVal();
  const auto abi = codegen::FindAbi(name);
  RaiseIf<SppIdentifierUnknownError>(
    abi == nullptr,
    ERR_ARGS(*literal, "convention", ClosestMatch(name, codegen::AbiNames())));
  return abi;
}

SPP_MOD_END
