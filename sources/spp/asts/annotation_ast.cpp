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
import spp.asts.type_identifier_ast;
import spp.asts.type_statement_ast;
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
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, Abi);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  using namespace spp::asts::utils;
  using namespace spp::analyse::utils;

  /// The visibility a visibility annotation names, or "Nullopt" for any other
  /// annotation. Casts between the builtin annotation name enum, and the known
  /// visibility enum (1-to-1).
  static auto _VisibilityOf(
    annotation_utils::BuiltinAnnotation builtin) -> Opt<Visibility>;
}

/// [CHECKED]
auto spp::asts::_VisibilityOf(
  const annotation_utils::BuiltinAnnotation builtin) -> Opt<Visibility> {
  // The visibility builtins share Visibility's values.
  using A = annotation_utils::BuiltinAnnotation;
  if (builtin < A::kPublic or builtin > A::kPrivate) { return Nullopt; }
  return static_cast<Visibility>(std::to_underlying(builtin));
}

SPP_MOD_BEGIN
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

spp::asts::AnnotationAst::~AnnotationAst() = default;

auto spp::asts::AnnotationAst::PosStart() const -> std::size_t {
  // Use the "!" token.
  return TokExclamationMark->PosStart();
}

auto spp::asts::AnnotationAst::PosEnd() const -> std::size_t {
  // Use the "name" token.
  return Name->PosEnd();
}

auto spp::asts::AnnotationAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<AnnotationAst>(
    AstClone(TokExclamationMark),
    AstClone(Name),
    AstClone(GnArgGroup),
    AstClone(FnArgGroup));
  ast->_Ctx = _Ctx;
  ast->_Scope = _Scope;
  ast->_Target = _Target;
  ast->Builtin = Builtin;
  ast->_BuiltinResolved = _BuiltinResolved;
  return ast;
}

auto spp::asts::AnnotationAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokExclamationMark);
  SPP_STRING_APPEND(Name);
  SPP_STRING_APPEND(GnArgGroup);
  SPP_STRING_APPEND(FnArgGroup);
  SPP_STRING_END;
}

auto spp::asts::AnnotationAst::operator==(
  AnnotationAst const &that) const -> bool {
  // Annotation equality is based on the name.
  return *Name == *that.Name;
}

auto spp::asts::AnnotationAst::Stage1_PreProcess(
  Ast *ctx) -> void {
  // Default AST processing (sets context).
  Ast::Stage1_PreProcess(ctx);
}

auto spp::asts::AnnotationAst::Stage2_GenTopLvlScopes(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  // Default AST processing (sets scope).
  Ast::Stage2_GenTopLvlScopes(sm, meta);
}

auto spp::asts::AnnotationAst::Stage4_ResolveDeclarations(
  ScopeManager *sm, CompilerMetaData *) -> void {
  IMPORT_UTILS;
  // Get the fully qualified name of the annotation, to bypass
  // "use"-imports annotations. Needed to check if we are
  // currently analysing a "!annotation" annotation.
  if (not _ResolveBuiltin(sm)) { return; }
  const auto func_ctx = _Ctx->To<FunctionPrototypeAst>();

  // Early-apply the visibility annotations as some stage 5
  // mechanics need it in asts that can have visibility. An "ffi"
  // function or class is public: it is what C names, or holds.
  const auto vis = Builtin == annotation_utils::BuiltinAnnotation::kFfi
    ? Opt(Visibility::kPublic)
    : _VisibilityOf(Builtin);
  if (vis.has_value()) {
    if (const auto vis_ctx = _Ctx->To<mixins::VisibilityAst>()) {
      vis_ctx->Visibility = {*vis, this};
    }
  }

  // If this is a "!annotation" annotation, check that it is
  // a valid target (unique for this ast), as a cmp function,
  // so future steps can read off it properly. Root of all
  // annotations.
  if (Builtin == annotation_utils::BuiltinAnnotation::kAnnotation) {
    RaiseIf<SppAnnotationTargetNotACmpFunctionError>(
      not(func_ctx and func_ctx->TokCmp),
      ERR_ARGS(*this, *_Ctx));
    func_ctx->MarkAsAnnotation();
    func_ctx->GetAnnotationInfo()->Definition = this;
  }
}

auto spp::asts::AnnotationAst::Stage5_LoadSupScopes(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;

  // Analyse the target to ensure that it is valid. This needs
  // to *not* include the "()" call on it, just the actual
  // identifier. As "()" are optional, we need to branch on that.
  {
    const auto _meta_guard = MetaGuard(meta);
    meta->IgnoreAccessModifierViolations = true;
    const auto pf = Name->To<PostfixExpressionAst>();
    pf != nullptr and pf->Op->To<PostfixExpressionOperatorFunctionCallAst>()
      ? pf->Lhs->Stage7_AnalyseSemantics(sm, meta)
      : Name->Stage7_AnalyseSemantics(sm, meta);
  }

  // Resolved in stage 4, unless its function was not found yet.
  if (not _BuiltinResolved) { _ResolveBuiltin(sm); }

  // For the known builtin annotations, they will attempt to
  // modify their contextual objects if possible, for required
  // behaviour like virtual and abstract tags on function
  // prototypes. If the context is incorrect, nothing happens,
  // and a later stage will pickup the error, as there is a
  // unified target-checking mechanism (custom and builtin).
  using A = annotation_utils::BuiltinAnnotation;
  const auto fun_ctx = _Ctx->To<FunctionPrototypeAst>();
  const auto cls_ctx = _Ctx->To<ClassPrototypeAst>();
  switch (Builtin) {
    // An intrinsic function is a "builtin", and the compiler will
    // generate raw LLVM IR for it. This typically leverages LLVM
    // intrinsics, but sometimes involves larger functions that
    // cannot be expression in S++ (pointer maths for example).
    case A::kIntrinsic:
      if (fun_ctx) { fun_ctx->BuiltinAnnotation = this; }
      break;

    // Mark a visibility-enabled ast with the visibility it names.
    case A::kPublic:
    case A::kPackage:
    case A::kProtected:
    case A::kPrivate:
      if (const auto vis_ctx = _Ctx->To<mixins::VisibilityAst>()) { vis_ctx->Visibility = {*_VisibilityOf(Builtin), this}; }
      break;

    // Mark a method as "virtual" (overridable) or "abstract" (to
    // be overridden).
    case A::kVirtualMethod:
      if (fun_ctx) { fun_ctx->VirtualAnnotation = this; }
      break;
    case A::kAbstractMethod:
      if (fun_ctx) { fun_ctx->AbstractAnnotation = this; }
      break;

    // Mark a function as "ffi", additionally providing a linkage
    // name, and a unit test as non-callable: both are public (an
    // "ffi" one since stage 4). An "ffi" function or class takes
    // the C convention, unless a "!conv" names another (checked
    // against "ffi" in stage 7).
    case A::kFfi:
      if (fun_ctx) {
        fun_ctx->FfiAnnotation = this;
        if (fun_ctx->DeclaredAbi == nullptr) { fun_ctx->DeclaredAbi = &codegen::GetCAbi(); }
      }
      if (cls_ctx) {
        cls_ctx->FfiAnnotation = this;
        const auto cls_sym = sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name);
        if (cls_sym->Markers.DeclaredAbi == nullptr) { cls_sym->Markers.DeclaredAbi = &codegen::GetCAbi(); }
      }
      break;

    // Name the convention a function is called with, or a class is
    // laid out by. A name no convention has is an unknown one.
    case A::kConv: {
      const auto abi = _NamedAbi();
      if (fun_ctx) {
        fun_ctx->ConvAnnotation = this;
        fun_ctx->DeclaredAbi = abi;
      }
      if (cls_ctx) {
        cls_ctx->ConvAnnotation = this;
        sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name)->Markers.DeclaredAbi = abi;
      }
      break;
    }
    case A::kTest:
      if (fun_ctx) { fun_ctx->TestAnnotation = this; }
      if (fun_ctx) { fun_ctx->Visibility = {Visibility::kPublic, this}; }
      break;

    // Mark a class as a "zero type" (Todo: does this have an attr
    // count check?), or as a thread hazard, so neither it nor
    // anything holding one may cross a thread boundary.
    case A::kZeroType:
      if (cls_ctx) {
        sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name)->Markers.ZeroType = true;
        cls_ctx->ZeroTypeAnnotation = this;
      }
      break;
    case A::kThreadHazard:
      if (cls_ctx) { sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name)->Markers.ThreadHazard = true; }
      break;
    case A::kMustUse:
      if (cls_ctx) { sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name)->Markers.MustUse = true; }
      break;

    // Mark a class as a smart pointer: one "T" behind one "NonNull[T]" (checked in stage 7), so "P[Label]" coerces
    // into "P[dyn W]" and "P[dyn W]" carries the vtable.
    case A::kSmartPointer:
      if (cls_ctx) {
        sm->CurrentScope->FindHeadSymbol(*cls_ctx->Name)->Markers.SmartPointer = true;
        cls_ctx->SmartPointerAnnotation = this;
      }
      break;

    // Mark a function's llvm inlining (which kind is read off
    // "Builtin" at codegen), or its temperature.
    case A::kLlvmInline:
    case A::kLlvmAlwaysInline:
    case A::kLlvmNoInline:
      if (fun_ctx) { fun_ctx->InlineAnnotation = this; }
      break;
    case A::kLlvmHot:
    case A::kLlvmCold:
      if (fun_ctx) { fun_ctx->TemperatureAnnotation = this; }
      break;

    // A custom annotation, "!annotation" (stage 4), "!cfg" (before
    // analysis) and "!versioned" (documentation) do nothing here.
    default:
      break;
  }
}

auto spp::asts::AnnotationAst::ConvName() const -> Str {
  const auto arg = _ConvNameArg();
  const auto literal = arg != nullptr ? arg->To<StringLiteralAst>() : nullptr;
  return literal != nullptr ? literal->CppVal() : Str();
}

auto spp::asts::AnnotationAst::_ConvNameArg() const -> ExpressionAst const* {
  // The name is "!conv"'s one argument, given by keyword or not.
  const auto keyword = FnArgGroup->At("name");
  const auto arg = keyword != nullptr ? keyword : FnArgGroup->Args.empty() ? nullptr : FnArgGroup->Args.front().get();
  return arg != nullptr ? arg->Val.get() : nullptr;
}

auto spp::asts::AnnotationAst::_NamedAbi() const -> Abi const* {
  IMPORT_UTILS;
  // With no name, the call to "conv" this is checked as in stage 7
  // reports the missing argument; anything but a literal names no
  // convention it can be read from here.
  const auto arg = _ConvNameArg();
  if (arg == nullptr) { return nullptr; }

  const auto literal = arg->To<StringLiteralAst>();
  RaiseIf<SppIdentifierUnknownError>(
    literal == nullptr,
    ERR_ARGS(*arg, "convention (a string literal)"));

  const auto name = literal->CppVal();
  const auto abi = codegen::FindAbi(name);
  if (abi == nullptr) {
    Raise<SppIdentifierUnknownError>(
      ERR_ARGS(*literal, "convention", spp::utils::strings::ClosestMatch(name, codegen::AbiNames())));
  }
  return abi;
}

auto spp::asts::AnnotationAst::_ResolveBuiltin(
  ScopeManager *sm) -> bool {
  const auto sym = sm->CurrentScope->FindVarSymbolOutermost(*Name).first;
  if (sym == nullptr) { return false; }
  Builtin = analyse::utils::annotation_utils::BuiltinAnnotationOf(
    sym->FqName()->ToString());
  _BuiltinResolved = true;
  return true;
}

auto spp::asts::AnnotationAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Todo: Validate "Void" return type on annotation + test.

  // Convert the target into a function call to ensure it exists
  // a function (previous checks were just for the identifier
  // part).
  auto [fn, fn_ptr] = MakeUniqueAndRaw<PostfixExpressionOperatorFunctionCallAst>(
    std::move(GnArgGroup), std::move(FnArgGroup), nullptr);
  fn->Source.OriginalExpr = this;
  const auto pf = MakeUnique<PostfixExpressionAst>(
    AstClone(Name), std::move(fn));
  pf->Stage7_AnalyseSemantics(sm, meta);

  // Restore the function and generic arguments off of the
  // transformed function call.
  GnArgGroup = std::move(fn_ptr->GnArgGroup);
  FnArgGroup = std::move(fn_ptr->FnArgGroup);

  // Check the target function is an annotation (via the "!annotation"
  // annotation). The target function is shown from its own scope,
  // which can be another file than the annotation.
  const auto overload = fn_ptr->ResolvedProto();
  RaiseIf<SppAnnotationTargetNotAnAnnotationError>(
    not overload->GetAnnotationInfo(),
    ERR_ARGS(*this, *overload));

  // Stamp the overload as the "target" of this annotation. This
  // will be used for extensively for custom annotations.
  _Target = overload;
  _CheckTarget(sm, meta);
}

auto spp::asts::AnnotationAst::_CheckTarget(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  using annotation_utils::AnnotationInfo;

  // Load up different asts casts that an annotation may apply to.
  // These can receive the property fine-tune updates based on the
  // annotation.
  const auto annotation_info = _Target->GetAnnotationInfo();
  const auto outer_mod_ctx = _Ctx->GetAstCtx()->To<ModulePrototypeAst>();
  const auto outer_sup_ctx = _Ctx->GetAstCtx()->To<SupPrototypeFunctionsAst>();
  const auto outer_ext_ctx = _Ctx->GetAstCtx()->To<SupPrototypeExtensionAst>();

  // The mask reads sup constants (attached in stage 5.5) and may
  // run "cmp" functions (analysed ahead where one is not yet), so
  // it cannot be checked before the stage 5 effects. Each of those
  // only modifies a function or a class, whichever its annotation
  // applies to. Evaluate the context that this annotation can be
  // applied to.
  // The mask is a constant of the definition, so it is worked out once and kept on its info: per use, the scope's
  // name was lexed and parsed and the mask folded again (4.6% of a generic-heavy compile).
  const auto allowed_ctx = annotation_info->AllowedMask.has_value() ? *annotation_info->AllowedMask : [&] {
    const auto annotation_scope_name = INJECT_CODE("std::annotations", ParseExpression);
    const auto annotation_scope = const_cast<Scope*>(
      sm->CurrentScope->FindNsScope(annotation_scope_name.get()));
    auto tm = sm->NewManagerAt(annotation_scope);
    // The mask is constants combined by "|", which its key folds
    // without calling anything ("FoldCompValues"). Running the call
    // instead would reach the method "|" desugars to while it may
    // still be analysed: an annotation on "S32::bit_ior" itself is
    // checked as that method's own analysis begins.
    auto const &mask = *annotation_info->Definition->FnArgGroup->At("target")->Val;
    if (const auto folded = annotation_scope->FoldedCompAstOf(mask); folded != nullptr) {
      return folded->As<IntegerLiteralAst>()->CppVal<std::uint64_t>();
    }
    const auto _meta_guard = MetaGuard(meta);
    annotation_info->Definition->FnArgGroup->At("target")->Val->Stage7_AnalyseSemantics(&tm, meta);
    annotation_info->Definition->FnArgGroup->At("target")->Val->EvaluateCompTime(&tm, meta);
    const auto result = std::move(meta->CompTimeResult);
    return result->To<IntegerLiteralAst>()->CppVal<std::uint64_t>();
  }();
  annotation_info->AllowedMask = allowed_ctx;

  const auto target = annotation_info->Definition->FnArgGroup->At("target");

  // Error for incompatible asts when classes are not valid
  // targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<ClassPrototypeAst>() and not(allowed_ctx & AnnotationInfo::kClassContext),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when free functions are not
  // valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_mod_ctx and not(allowed_ctx & AnnotationInfo::kFunctionCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when methods are not valid
  // targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_sup_ctx and not(allowed_ctx & AnnotationInfo::kMethodCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when overriding methods are
  // not valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<FunctionPrototypeAst>() and outer_ext_ctx and not(allowed_ctx & AnnotationInfo::kExtensionContext),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when type statements are not
  // valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<TypeStatementAst>() and not(allowed_ctx & AnnotationInfo::kTypeStmtCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when cmp statements are not
  // valid targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    _Ctx->To<CmpStatementAst>() and not(allowed_ctx & AnnotationInfo::kCmpStmtCtx),
    ERR_ARGS(*_Ctx, *this, *target));

  // Error for incompatible asts when sup blocks are not valid
  // targets.
  RaiseIf<SppCalledAnnotationAppliedToInvalidAstError>(
    analyse::utils::sup_blocks::IsSupBlock(_Ctx) and not(allowed_ctx & AnnotationInfo::kSupCtx),
    ERR_ARGS(*_Ctx, *this, *target));
}

SPP_MOD_END
