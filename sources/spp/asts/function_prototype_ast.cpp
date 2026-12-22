module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>
#include <spp/codegen/macros.hpp>

module spp.asts.function_prototype_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.convention_ref_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_implementation_lowered_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.module_implementation_ast;
import spp.asts.module_prototype_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.string_literal_ast;
import spp.asts.sup_implementation_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.compiler_stages;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.orderable;
import spp.codegen.builtins;
import spp.codegen.llvm_abi;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_harden_codegen;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.strings;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);
use_alias(spp::codegen, LlvmFnWrapper);

namespace spp::asts {
  /// The instantiation whose body is being analysed.
  static thread_local auto analysing_gn_substitution =
    static_cast<FunctionPrototypeAst::GenericSubstitution const*>(nullptr);

}

SPP_MOD_BEGIN
spp::asts::FunctionPrototypeAst::FunctionPrototypeAst(
  decltype(Annotations) &&annotations,
  decltype(TokCmp) &&tok_cmp,
  decltype(TokFun) &&tok_fun,
  decltype(Name) name,
  decltype(GnParamGroup) &&generic_param_group,
  decltype(FnParamGroup) &&param_group,
  decltype(TokArrow) &&tok_arrow,
  decltype(ReturnType) return_type,
  decltype(Impl) &&impl) :
  AbstractAnnotation(nullptr),
  VirtualAnnotation(nullptr),
  TemperatureAnnotation(nullptr),
  FfiAnnotation(nullptr),
  ConvAnnotation(nullptr),
  DeclaredAbi(nullptr),
  BuiltinAnnotation(nullptr),
  TestAnnotation(nullptr),
  InlineAnnotation(nullptr),
  Annotations(std::move(annotations)),
  TokCmp(std::move(tok_cmp)),
  TokFun(std::move(tok_fun)),
  Name(std::move(name)),
  GnParamGroup(std::move(generic_param_group)),
  FnParamGroup(std::move(param_group)),
  TokArrow(std::move(tok_arrow)),
  ReturnType(std::move(return_type)),
  Impl(std::move(impl)),
  _NonGnImpl(nullptr),
  _LlvmFn(nullptr),
  _OwnerCtx(nullptr),
  _AnnotationInfo(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnParamGroup);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->Impl);
  Source.OriginalImpl = AstClone(this->Impl);
  _NonGnImpl = this;
  _LlvmFn = MakeShared<Shared<codegen::LlvmFnWrapper>>(nullptr);
}

spp::asts::FunctionPrototypeAst::~FunctionPrototypeAst() = default;

auto spp::asts::FunctionPrototypeAst::PosStart() const -> std::size_t {
  // Use the "fun"/"cor" token.
  return TokCmp ? TokCmp->PosStart() : TokFun->PosStart();
}

auto spp::asts::FunctionPrototypeAst::PosEnd() const -> std::size_t {
  // Use the return type.
  return ReturnType->PosEnd();
}

auto spp::asts::FunctionPrototypeAst::Clone() const -> Unique<Ast> {
  // FunctionPrototypeAst is abstract, so cloning it is not allowed.
  Ice(*this, "FunctionPrototypeAst is abstract: clone the SubroutinePrototypeAst or CoroutinePrototypeAst");
}

auto spp::asts::FunctionPrototypeAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n")
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokCmp).append(TokCmp ? " " : "");
  SPP_STRING_APPEND(TokFun).append(" ");
  SPP_STRING_APPEND(Name);
  SPP_STRING_APPEND(GnParamGroup);
  SPP_STRING_APPEND(FnParamGroup).append(" ");
  SPP_STRING_APPEND_RAW("-> ");
  SPP_STRING_APPEND(ReturnType).append(" ");
  SPP_STRING_APPEND(Impl);
  SPP_STRING_END;
}

auto spp::asts::FunctionPrototypeAst::GenerateLlvmDeclaration(
  ScopeManager &sm, codegen::LlvmCtx &ctx) -> Shared<codegen::LlvmFnWrapper> {
  IMPORT_UTILS;
  // Generate the return and parameter types.
  auto [is_generic, llvm_ret_type, llvm_param_types] = _IsPureGn(sm, ctx);

  if (not is_generic) {
    // An ffi function is declared under the symbol its annotation
    // names, because that is what the shared library exports and
    // what the linker will resolve against. Everything else gets
    // the S++ mangled name. Its parameters and return take the form
    // its convention gives them ("!conv", "C" for "!ffi"), which is
    // not always their LLVM values.
    const auto ffi_symbol = GetFfiSymbolName();
    auto const &abi = codegen::AbiOf(*this);
    const auto is_signed = [&](TypeAst const &type) {
      return type_predicates::IsTypeSignedInteger(type, *sm.CurrentScope);
    };
    const auto params_signed = FnParamGroup->Params
      | genex::views::transform([&](auto const &x) { return is_signed(*x->Type); })
      | genex::to<Vec>();
    const auto abi_params = abi.ParamsOf(llvm_param_types, params_signed, *ctx.Module);
    const auto declared_param_types = abi_params
      | genex::views::transform([](auto const &param) { return param.Declared; })
      | genex::to<Vec>();

    // Create the LLVM function type. A "..a: T" parameter is
    // never true C-ABI varargs - the call site ("BindSlots")
    // always collapses the trailing arguments into a single
    // tuple value ahead of time, so the callee is an ordinary
    // fixed-arity function whose last parameter happens to
    // have a tuple type.
    // A "GenOnce" is a "retcon.once" ramp: it returns its continuation with
    // what it yields, and takes the caller's buffer for its frame last
    // ("codegen::OnceRampType").
    const auto once_ramp = OnceYieldType() != nullptr;
    auto declared_params = declared_param_types;
    if (once_ramp) { declared_params.emplace_back(llvm::PointerType::get(*ctx.Context, 0)); }
    const auto declared_ret_type = once_ramp
      ? codegen::OnceRampType(llvm_ret_type, ctx)
      : abi.ReturnOf(codegen::DeclaredReturnType(llvm_ret_type, ctx));
    const auto llvm_fun_type = llvm::FunctionType::get(
      declared_ret_type, declared_params, false);

    // Shortcut for ffi functions: only ever one symbol
    // because of the C ABI compatibility. Enforced by the
    // generics ban too.
    if (ffi_symbol.has_value()) {
      if (const auto existing = ctx.Module->getFunction(*ffi_symbol); existing != nullptr) {
        *_LlvmFn = MakeShared<codegen::LlvmFnWrapper>(existing);
        return *_LlvmFn;
      }
    }

    // LLVM renames a function given a name already taken (".1"), which would
    // hide two functions mangling alike behind working calls.
    const auto symbol = ffi_symbol.has_value() ? *ffi_symbol : codegen::mangle::MangleFnName(*sm.CurrentScope, *this);
    if (ctx.Module->getFunction(symbol) != nullptr) { Ice(*this, "two functions mangle to \"" + symbol + "\""); }
    const auto created_llvm_func = llvm::Function::Create(
      llvm_fun_type, llvm::Function::ExternalLinkage, symbol, ctx.Module.get());
    const auto func = MakeShared<codegen::LlvmFnWrapper>(created_llvm_func);

    // Apply standard optimization flags for the function,
    // and read the inline annotation if its present. An s++
    // function never unwinds; a foreign one may (a C++ library
    // can throw), so it is marked for "ApplyFfiUnwindGuard"
    // to guard its calls rather than claimed not to.
    if (not ffi_symbol.has_value()) { func->Target->addFnAttr(llvm::Attribute::NoUnwind); }
    else { func->Target->addFnAttr(codegen::kFfiFnAttr); }
    abi.AddAttrs(*func->Target, abi_params, not once_ramp and is_signed(*ReturnType));
    // What the inlining and temperature annotations ask of the function.
    for (auto const *const annotation : {InlineAnnotation, TemperatureAnnotation}) {
      if (annotation == nullptr) { continue; }
      using A = annotation_utils::BuiltinAnnotation;
      switch (annotation->Builtin) {
        case A::kLlvmInline: func->Target->addFnAttr(llvm::Attribute::InlineHint); break;
        case A::kLlvmAlwaysInline: func->Target->addFnAttr(llvm::Attribute::AlwaysInline); break;
        case A::kLlvmNoInline: func->Target->addFnAttr(llvm::Attribute::NoInline); break;
        case A::kLlvmHot: func->Target->addFnAttr(llvm::Attribute::Hot); break;
        case A::kLlvmCold: func->Target->addFnAttr(llvm::Attribute::Cold); break;
        default: break;
      }
    }

    // The "willreturn" can't be auto added because of
    // functions that can crash (ie overflowing "+",
    // index/slice out of bounds, etc).
    if (ReturnType->IsNeverType()) {
      func->Target->addFnAttr(llvm::Attribute::NoReturn);
    }

    // Todo: Captures, NoFree (in non "del" methods), NoSync, NoRecurse
    //  (detect recursion in stage7), ZExt, SExt?

    // Each parameter's borrow, read as "ApplyFnAttrs" needs it ("BorrowParamAttrs", shared with closures). A "self"
    // parameter's type is a bare "Self", its convention held apart; "Self" is read as the enclosing type, as
    // "_IsPureGn" reads it.
    auto const &scope = *sm.CurrentScope;
    const auto enclosing_self = scope.FindEnclosingSelfType();
    const auto self_id = enclosing_self != nullptr ? scope.TypeIdOf(*enclosing_self) : nullptr;
    const auto param_attrs = FnParamGroup->Params
      | genex::views::transform([&](auto const &param) {
        const auto self_param = param->template To<FunctionParameterSelfAst>();
        auto const *const conv = self_param != nullptr ? self_param->Conv.get() : param->Type->GetConvention();
        if (conv == nullptr) { return codegen::FnParamAttrs(); }
        const auto pointee_id = analyse::scopes::SubstituteSelfId(
          scope.TypeIdOf(*param->Type->WithoutConvention()), self_id);
        return codegen::BorrowParamAttrs(
          TypeRef::Of(pointee_id, scope), *conv == ConventionTag::MUT, self_param != nullptr, scope, ctx);
      })
      | genex::to<Vec>();
    codegen::ApplyFnAttrs(*func->Target, param_attrs, 0);

    *_LlvmFn = func;
  }
  return *_LlvmFn;
}

auto spp::asts::FunctionPrototypeAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Get the name of either the module, sup, or sup-ext context name.
  Ast::Stage1_PreProcess(ctx);

  // Convert the "fun" function to a "sup" superimposition of a "Fun[Mov|Mut|Ref]" type over a mock type.
  auto mock_class_name = TypeIdentifierAst::FromIdentifier(*Name->ToFnIdentifier());
  auto function_type = _DeduceMockClsType();

  // If this is the first overload being converted, then the class needs to be made for the mock type. Every member of
  // the context is looked at per function, so by kind ("To"), not "dynamic_cast", and stopping at the first match. By
  // name: the mock's is one identifier, and the shared pointers "WithoutGns" gives are never equal, which made every
  // overload its own mock class and constant (two constants of one name, which LLVM renamed apart).
  auto &ctx_members = AstMembers(*ctx);
  const auto needs_generation = genex::none_of(ctx_members, [&mock_class_name](auto const &x) {
    auto const *const cls = x->template To<ClassPrototypeAst>();
    auto const *const last = cls != nullptr ? cls->Name->LastTypePart() : nullptr;
    return last != nullptr and last->NameId() == mock_class_name->NameId();
  });

  if (needs_generation) {
    auto mock_class_ast = MakeUnique<ClassPrototypeAst>(
      SPP_NO_ANNOTATIONS, nullptr, AstClone(mock_class_name), nullptr, nullptr);
    auto mock_constant_value = MakeUnique<ObjectInitializerAst>(AstClone(mock_class_name), nullptr);
    auto mock_constant_ast = MakeUnique<CmpStatementAst>(
      SPP_NO_ANNOTATIONS, nullptr, AstClone(Name), nullptr, AstClone(mock_class_name), nullptr,
      std::move(mock_constant_value));

    ctx_members.emplace_back(std::move(mock_class_ast));
    ctx_members.emplace_back(std::move(mock_constant_ast));
  }

  // Superimpose the function type over the mock class. The function itself moves into the "sup", taken out of the
  // context that owns it: a owned (the whole body, twice more, the original then destroyed) was ~0.6% of a compile.
  // The "sup"'s generic parameters are the function's own, read before the inherited ones are added below.
  const auto owner = genex::find_if(ctx_members, [this](auto const &x) { return x.get() == this; });
  SPP_ASSERT(owner != ctx_members.end());
  auto owned = Unique<FunctionPrototypeAst>(static_cast<FunctionPrototypeAst*>(owner->release()));
  auto mock_gn_params = GnParamGroup->OptionalToRequired();
  auto sup_ext_impl_members = Vec<Unique<Ast>>();

  // A method inherits its "sup" block's parameters, so each instantiation of the block gets its own instantiation of
  // the method, bound like the method's own parameters. They are marked inherited, so the method declares no symbols
  // for them: its body resolves them to the block's, which an instantiation of the block has bound.
  const auto sup_fn_ctx = ctx->To<SupPrototypeFunctionsAst>();
  const auto sup_ext_ctx = ctx->To<SupPrototypeExtensionAst>();
  if (const auto sup_gn_params = sup_fn_ctx != nullptr
    ? sup_fn_ctx->GnParamGroup.get()
    : sup_ext_ctx != nullptr
    ? sup_ext_ctx->GnParamGroup.get()
    : nullptr; sup_gn_params != nullptr) {
    const auto inherited = sup_gn_params->OptionalToRequired();
    auto &own = owned->GnParamGroup->Params;

    inherited->Params |= genex::actions::remove_if([&own](auto const &p) {
      return genex::any_of(own, [&p](auto const &o) { return *o->Name == *p->Name; });
    });
    for (auto const &p : inherited->Params) { p->IsInherited = true; }

    auto at = 0uz;
    while (at < own.size() and own[at]->GetOrderTag() == utils::OrderableTag::kRequiredParam) { ++at; }
    own.insert(
      own.begin() + static_cast<std::ptrdiff_t>(at),
      std::make_move_iterator(inherited->Params.begin()),
      std::make_move_iterator(inherited->Params.end()));
  }

  for (auto const &a : owned->Annotations) { a->Stage1_PreProcess(FromPtr(owned.get())); }
  sup_ext_impl_members.emplace_back(std::move(owned));
  auto mock_sup_ext_impl = MakeUnique<SupImplementationAst>(nullptr, std::move(sup_ext_impl_members), nullptr);
  auto mock_sup_ext = MakeUnique<SupPrototypeExtensionAst>(
    decltype(SupPrototypeExtensionAst::Annotations)(), nullptr,
    std::move(mock_gn_params), std::move(mock_class_name), nullptr,
    std::move(function_type), std::move(mock_sup_ext_impl));
  mock_sup_ext->SetAstCtx(FromPtr(_Ctx));

  // Manipulate the context body with the new mock
  // superimposition extension, dropping the slot the function
  // was moved out of.
  ctx_members.insert(ctx_members.begin(), std::move(mock_sup_ext));
  ctx_members |= genex::actions::remove_if([](auto const &x) { return x == nullptr; });
}

auto spp::asts::FunctionPrototypeAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using analyse::scopes::ScopeBlockName;

  // Create a new scope for the function prototype, and
  // move into it.
  auto scope_name = ScopeBlockName::FromParts(
    "function", {Name.get()}, PosStart());
  sm.CreateAndMoveIntoNewScope(std::move(scope_name), *this);
  Ast::Stage2_GenTopLvlScopes(sm, meta);

  // If there is a self parameter in a free function, throw
  // as error.
  RaiseIf<SppSelfIdentifierInvalidContextError>(
    _Ctx->To<ModulePrototypeAst>() and FnParamGroup->GetSelfParam() != nullptr,
    ERR_ARGS(*FnParamGroup->GetSelfParam()));

  // Run steps for the annotations.
  for (auto const &a : Annotations) { a->Stage2_GenTopLvlScopes(sm, meta); }

  // Generate the generic parameters and attributes of the
  // function.
  GnParamGroup->Stage2_GenTopLvlScopes(sm, meta);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &) -> void {
  // Skip the function scope, as it is already generated.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Skip the function scope, as it is already qualified.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  for (auto const &a : Annotations) { a->Stage4_ResolveDeclarations(sm, meta); }
  GnParamGroup->Stage4_ResolveDeclarations(sm, meta);
  Impl->Stage4_ResolveDeclarations(sm, meta);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Analyse the signature before sup scopes are attached.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  for (auto const &a : Annotations) { a->Stage5_LoadSupScopes(sm, meta); }

  // Ensure overloads have the same visibility: the mock reads
  // the latest overload's, which this one is checked against
  // where it was written.
  if (Name and not Name->Val.starts_with("$")) {
    if (const auto *outer_scope = sm.CurrentScope->Parent != nullptr ? sm.CurrentScope->Parent->Parent : nullptr) {
      if (const auto mock_sym = outer_scope->FindVarSymbol(FromPtr(Name.get()), true)) {
        if (mock_sym->Kind == VariableKind::FnMock) {
          // Enforce that all overloads have the same
          // visibility.
          auto const *const prev = mock_sym->VisibilityFrom;
          RaiseIf<SppFunctionOverloadVisibilityMismatchError>(
            prev != nullptr and prev->Visibility.second != nullptr and prev->Visibility.first != Visibility.first,
            ERR_ARGS(*prev->Visibility.second, *this, *Visibility.second));
          mock_sym->VisibilityFrom = this;
        }
      }
    }
  }

  FnParamGroup->Stage7_AnalyseSemantics(sm, meta);
  ReturnType = type_resolution::AnalyseWrittenType(
    *ReturnType, sm, meta, type_resolution::SelfPolicy::kKeep);

  // Ensure the function's return type does not have
  // a convention.
  common_errors::RequireNotBorrowed(*ReturnType, *ReturnType, "function return type", sm);

  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using generate::common_types_precompiled::SELF_VAR;

  // Perform conflict checking before standard semantic
  // analysis errors due to multiple possible prototypes.
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);
  for (auto const &param : FnParamGroup->GetAllParams()) {
    param->Type->Stage7_AnalyseSemantics(sm, meta);
  }
  ReturnType->Stage7_AnalyseSemantics(sm, meta);

  const auto mod_ctx = _Ctx->To<ModulePrototypeAst>();
  const auto type_scope = mod_ctx
    ? sm.CurrentScope->GetParentModule()
    : _Ctx->GetAstScope()->FindTypeSymbol(FromPtr(AstName(*_Ctx).get()))->LinkedScope;

  // Error if there are conflicts. This has to run here rather
  // than in stage 5, because sup scopes are only attached once
  // every module has finished stage 5, so a type's methods
  // aren't reachable from its class scope until now. The
  // conflicting overload is shown from its own scope: a
  // "sup" block in another module puts it in another file.
  const auto [conflict, conflict_scope] = fn_signatures::CheckForConflictingOverload(
    *sm.CurrentScope, FromPtr(type_scope), *this, sm, meta);
  RaiseIf<SppFunctionPrototypeConflictError>(
    conflict,
    ERR_ARGS(*conflict, *this));

  // New version
  if (const auto self_param = FnParamGroup->GetSelfParam()) {
    const auto self_sym = sm.CurrentScope->FindVarSymbol(FromPtr(SELF_VAR.get()), true);
    const auto self_conv = self_param->Conv.get();

    const auto enclosing_self = sm.CurrentScope->FindEnclosingSelfType();
    self_sym->Type = self_type::SubstituteSelf(*self_sym->Type, FromPtr(enclosing_self.get()), *sm.CurrentScope, sm, meta)
      ->WithConvention(AstClone(self_conv));

    for (auto const &param : FnParamGroup->GetAllParams()) {
      const auto var_sym = sm.CurrentScope->FindVarSymbol(FromPtr(param->ExtractName().get()));
      if (var_sym == nullptr) { continue; } // Destructuring parameters.
      var_sym->Type = self_type::SubstituteSelf(*var_sym->Type, FromPtr(enclosing_self.get()), *sm.CurrentScope, sm, meta);
    }
  }

  // The parameters' defaults are analysed once every prototype's
  // stage 6 has run, rather than here. Only a prototype that has
  // one is queued.
  if (not FnParamGroup->GetOptionalParams().empty()) {
    _PendingDefaults.emplace_back(this, meta.IsTestHarness);
  }

  // A parameter whose type is "Void" is no parameter. Removed
  // once its type is known, so every call is checked against, and
  // the declaration is generated with, the same parameters. An
  // instantiation of a generic one removes its own as it is made.
  FnParamGroup->RemoveVoidParams(*sm.CurrentScope);

  // If this is a !compiler_builtin function, swap in the lowered
  // implementation now (stage 6), so that the lowered (comptime)
  // body is available to any comp-time call regardless of definition
  // order.
  _InstallLoweredImpl(sm);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::_InstallLoweredImpl(
  ScopeManager &sm) -> void {
  IMPORT_UTILS;
  //
  if (BuiltinAnnotation) {
    // The builtin is resolved once, here, and kept on the lowered
    // implementation; every later stage reads it from there.
    const auto name = *GetIntrinsicName();
    const auto builtin = codegen::builtins::kBuiltinFuncs.find(name);
    const auto err1 = "compiler_builtin function '" + name + "' is not registered in kBuiltinFuncs";
    if (builtin == codegen::builtins::kBuiltinFuncs.end()) { Ice(*Name, *sm.CurrentScope, err1); }

    const auto err2 = "compiler_builtin function '" + name + "' missing builtin comptime implementation";
    if (TokCmp != nullptr and builtin->second.CompTimeImpl == nullptr) { Ice(*TokCmp, *sm.CurrentScope, err2); }

    auto lowered_impl = FunctionImplementationLoweredAst::NewEmpty();
    lowered_impl->SetBuiltin(builtin->second);
    lowered_impl->SetProtoPtr(*this);
    Impl = std::move(lowered_impl);

    // Clear uninitialized memory (the AstNodes) as original
    // nodes in unique pointers have been destroyed from the
    // "lowered" node swapping.
    const auto forget_body_asts = [](auto const &self, Scope const *scope) -> void {
      for (auto const &child : scope->Children) {
        child->AstNode = nullptr;
        self(self, child.get());
      }
    };
    forget_body_asts(forget_body_asts, sm.CurrentScope);
  }
}

auto spp::asts::FunctionPrototypeAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  if (_SkipIfAnalysedAhead(sm)) { return; }
  _AnalyseSignature(sm, meta);

  // The body, in its function's context ("_EnclosingRetType" the return type it is checked against); what a kind of
  // function checks before ("_BeforeBody") and after ("_AfterBody").
  // Put back (the heavy fields too) when the body is done.
  {
    const auto _fn_guard = MetaGuard(meta, true);
    meta.EnterFn(FromPtr(TokFun.get()), _EnclosingRetType(sm, *ReturnType), ReturnType, *sm.CurrentScope);
    meta.EnclosingFnCmp = TokCmp.get();
    _BeforeBody(sm, meta);
    Impl->Stage7_AnalyseSemantics(sm, meta);
    _AfterBody(sm, meta);
    sm.MoveOutOfCurrentScope();
  }
  meta.EnclosingLoops.clear();
  _Stage7 = _Stage7Progress::kDone;
}

auto spp::asts::FunctionPrototypeAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  sm.MoveToNextScope();
  const auto llvm_func = GetLlvmFn();
  const auto llvm_func_target = llvm_func != nullptr ? llvm_func->Target : nullptr;

  // An "@ffi" function is a declaration and will receive its implementation from the linker. Nothing needs to be
  // emitted into it.
  if (FfiAnnotation != nullptr) {
    ctx.Builder.ClearInsertionPoint();
    sm.SkipSubtree(*sm.CurrentScope);
    sm.MoveOutOfCurrentScope();
    return nullptr;
  }

  // A template ("_IsPureGn" declined to declare it) or an uninstantiable signature. There is no llvm function to emit
  // into, so nothing here applies to it: not an entry block (which would be built parentless, and leak), not the
  // enclosing function meta data, and not the return type lookup, which a template's return type need not even
  // satisfy. Only its instantiations have bodies, and those are emitted below.
  if (llvm_func_target == nullptr) {
    sm.SkipSubtree(*sm.CurrentScope);
    sm.MoveOutOfCurrentScope();
    _CodeGenGnSubstitutions(sm, meta, ctx);
    return nullptr;
  }

  // A body is only ever emitted from its own module's walk (an instantiation's from its template's:
  // "_CodeGenGnSubstitutions"), so whatever it declares in "ctx.Module" lands beside it.
  if (llvm_func_target->getParent() != ctx.Module.get()) {
    Ice(*this, "a function body emitted from another module's walk");
  }

  // The entry block, its debug info a subprogram at the prototype.
  const auto entry_bb = codegen::BeginFnBody(ctx, *llvm_func_target, PosStart());

  // What a kind of function emits before its parameters ("_EmitPrologue", a coroutine's boot), the parameters, then
  // its body ("_EmitBody") and end ("_EmitEpilogue") in the body's context. Put back when the body is done.
  {
    const auto _meta_guard = MetaGuard(meta, true);
    _EmitPrologue(sm, meta, ctx);
    FnParamGroup->Stage11_CodeGen(sm, meta, ctx);
    GnParamGroup->Stage11_CodeGen(sm, meta, ctx);
    meta.EnterFn(FromPtr(TokFun.get()), _EnclosingRetType(sm, *ReturnType), ReturnType, *sm.CurrentScope);
    if (OnceYieldType() != nullptr) { meta.EnclosingFnKind = meta::FnKind::kOnce; }
    meta.TemporaryBase = codegen::TemporaryDepth(ctx);
    _EmitBody(sm, meta, ctx);
    _EmitEpilogue(*entry_bb, sm, meta, ctx);
    VALIDATE_LLVM;
  }
  sm.MoveOutOfCurrentScope();
  _CodeGenGnSubstitutions(sm, meta, ctx);
  return nullptr;
}

auto spp::asts::FunctionPrototypeAst::_EmitPrologue(
  ScopeManager &, CompilerMetaData &, codegen::LlvmCtx &) -> void {
}

auto spp::asts::FunctionPrototypeAst::_EmitBody(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  // A builtin's IR comes from a codegen module (an ffi function has returned). An abstract method still has a body,
  // just an empty one.
  Impl->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::FunctionPrototypeAst::_EmitEpilogue(
  llvm::BasicBlock &entry_bb, ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void {
  // A builtin whose codegen module emitted nothing leaves no body. Otherwise the drops at the body's end, and a return
  // if it has none (an abstract method is never called, but llvm needs the terminator).
  if (BuiltinAnnotation) {
    if (entry_bb.empty()) {
      entry_bb.eraseFromParent();
      ctx.Builder.ClearInsertionPoint();
    }
    return;
  }
  codegen::EmitOwnedDrops(*sm.CurrentScope, _Drops.End, *this, sm, meta, ctx);
  if (not ctx.Builder.GetInsertBlock()->hasTerminator()) { codegen::EmitFnReturn(nullptr, ctx); }
}

auto spp::asts::FunctionPrototypeAst::_EnclosingRetType(
  ScopeManager const &sm, TypeAst const &ret) -> Shared<TypeAst> {
  // The qualified name, keeping what was written: its text (errors point at it) and its convention (a symbol's name
  // has none).
  return sm.CurrentScope->FindTypeSymbol(ret)->FqName()
    ->WithSourceSpanOf(ret)->WithConvention(AstClone(ret.GetConvention()));
}

auto spp::asts::FunctionPrototypeAst::_BeforeBody(
  ScopeManager &, CompilerMetaData &) -> void {
}

auto spp::asts::FunctionPrototypeAst::_AfterBody(
  ScopeManager &, CompilerMetaData &) -> void {
}

auto spp::asts::FunctionPrototypeAst::_AnalyseSignature(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Move into the function scope, as it is now ready for
  // semantic analysis.
  sm.MoveToNextScope();
  _Stage7 = _Stage7Progress::kAnalysing;

  for (auto const &a : Annotations) { a->Stage7_AnalyseSemantics(sm, meta); }

  // Each parameter and the return hold a value of their types (a borrow, of what it borrows), judged as written; an
  // instance's substituted ones are judged where its arguments are chosen (the call).
  if (InstanceReturnTypeId == nullptr) {
    for (auto const &param : FnParamGroup->GetAllParams()) {
      auto const *const written = param->Source.OriginalType.get();
      common_errors::RequireHoldableByValue(
        *param->Type, *param->Type, "parameter", *sm.CurrentScope, meta, false, FromPtr(written));
    }
    common_errors::RequireHoldableByValue(*ReturnType, *ReturnType, "return value", *sm.CurrentScope, meta);
  }

  // A unit test is entered by the test harness, which has
  // nothing to pass it and nowhere to put a result, so its
  // signature is fixed. Checked here rather than where the
  // annotation binds, because that runs per-annotation and
  // has no view of the rest of the prototype.
  if (TestAnnotation != nullptr) {
    const auto bad = [&](const StrView requirement) {
      Raise<SppUnitTestInvalidSignatureError>(ERR_ARGS(*TestAnnotation, *Name, requirement));
    };
    if (TokCmp != nullptr) { bad("is a 'cmp' function"); }
    if (not FnParamGroup->Params.empty()) { bad("declares parameters"); }
    if (not GnParamGroup->Params.empty()) { bad("declares generic parameters"); }
    if (not type_predicates::IsTypeVoid(TypeRef::Of(*ReturnType, *sm.CurrentScope), *sm.CurrentScope)) {
      bad("does not return 'Void'");
    }
  }

  // A foreign convention is for a function implemented outside
  // S++, so only an "!ffi" one takes it, and takes nothing else.
  if (ConvAnnotation != nullptr) {
    const auto is_ffi = FfiAnnotation != nullptr;
    RaiseIf<SppIdentifierUnknownError>(
      codegen::AbiOf(*this).IsForeign() != is_ffi,
      ERR_ARGS(
        *ConvAnnotation, is_ffi ? "convention for an '!ffi' function" : "convention for a function defined in s++",
        spp::utils::strings::ClosestMatch(ConvAnnotation->ConvName(), codegen::AbiNames(is_ffi))));
  }

  // An ffi function body is in C, so there is no body
  // expressible in S++.
  RaiseIf<SppEmptyBodyRequiredError>(
    FfiAnnotation != nullptr and not Impl->Members.empty(),
    ERR_ARGS(
      *FfiAnnotation, *Impl->Members.front(), "an '!ffi' function", "the linker resolves the implementation from C"));

  // An abstract function body is never ran (unreachable)
  // so must be empty.
  RaiseIf<SppEmptyBodyRequiredError>(
    AbstractAnnotation != nullptr and not Impl->Members.empty(),
    ERR_ARGS(
      *AbstractAnnotation, *Impl->Members.front(), "an '!abstract_method' method", "abstract methods aren't callable"));

  // Analyse the generic parameter group, and the parameter
  // group.
  for (auto const &p : FnParamGroup->GetNonSelfParams()) {
    p->Stage6_PreAnalyseSemantics(sm, meta);
  }
  GnParamGroup->Stage7_AnalyseSemantics(sm, meta);

  // Note: the !compiler_builtin lowered-implementation swap
  // now happens in Stage6_PreAnalyseSemantics, so that the
  // lowered comptime body is available to dependent comp-time
  // calls regardless of definition order.

  // The scope is left open: the body is analysed in it ("Stage7_AnalyseSemantics").
}

auto spp::asts::FunctionPrototypeAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Move into the function scope, as it is now ready for
  // memory checking.
  IMPORT_UTILS;
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _Scope);

  // Check the memory for the parameter group and implementation.
  // "EnclosingFnScope" is set here as well as in stage
  // 7, because the early-exit drop collection needs to know
  // where to stop walking outwards.
  {
    const auto _meta_guard = MetaGuard(meta, true);
    meta.EnclosingFnScope = sm.CurrentScope;
    const auto _flow = memory_state::BodyFlow(*sm.CurrentScope);
    _CheckBodyMemory(sm, meta);
  }

  // What the function's own scope holds - its parameters and
  // its generic parameters - which can be named anywhere in
  // it, for an editor offering names.
  if (lsp::resolution_index::IsEnabled()) {
    lsp::resolution_index::RecordScopeOf(*this, sm);
  }

  // Move out of the function scope, as it is now complete.
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::FunctionPrototypeAst::Stage8_AfterParams(
  ScopeManager &, CompilerMetaData &) -> void {
  // A subroutine has nothing to record at its start.
}

auto spp::asts::FunctionPrototypeAst::_CheckBodyMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  FnParamGroup->Stage8_CheckMemory(sm, meta);
  Stage8_AfterParams(sm, meta);
  Impl->Stage8_CheckMemory(sm, meta);

  // A function whose body is not written in S++ is exempt: an
  // intrinsic is implemented by code generation, an ffi function
  // by a foreign library, and an abstract method by whoever
  // overrides it. There is no body that could have consumed the
  // parameters, so there is nothing to hold to the rule.
  if (BuiltinAnnotation == nullptr and FfiAnnotation == nullptr and AbstractAnnotation == nullptr
    and not Impl->Diverges(sm, meta)) {
    _Drops.End = drop_utils::EndRegion(*sm.CurrentScope, *Impl, sm, meta);
  }
}

auto spp::asts::FunctionPrototypeAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Create the declaration, but not the definition, of the
  // function. This allows for order-agnostic behaviour.
  sm.MoveToNextScope();

  // This walk visits every module with that module's own context,
  // so it is where a prototype learns which module owns it. Read
  // back through "OwnerCtx", including by instantiations minted
  // after this stage, which have no stamp of their own.
  _OwnerCtx = &ctx;

  // Handle the main function prototype.
  GenerateLlvmDeclaration(sm, ctx);

  // Handle generic substitutions of a function.
  for (auto const &sub : _GnSubstitutions) {
    if (not sub.IsRequired or not sub.IsConcrete) { continue; }
    sub.Proto->_OwnerCtx = &ctx;
    auto tm = sm.NewManagerAt(FromPtr(sub.WalkScope()));
    sub.Proto->GenerateLlvmDeclaration(tm, ctx);
  }

  // Manual scope skipping.
  sm.SkipSubtree(*sm.CurrentScope);
  return nullptr;
}

auto spp::asts::FunctionPrototypeAst::_CodeGenGnSubstitutions(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void {
  // Emit the bodies of this prototype's instantiations. Their own bodies
  // were analysed by the monomorphisation stage, which ran to a fixed
  // point before any code generation: an instantiation reached only from
  // inside another generic body would otherwise be discovered here,
  // after the module owning its template had already been walked past.
  for (auto const &sub : _GnSubstitutions) {
    if (not sub.IsRequired or not sub.IsConcrete) { continue; }
    auto tm = sm.NewManagerAt(FromPtr(sub.WalkScope()));
    GnParamGroup->Stage11_CodeGen(tm, meta, ctx);
    sub.Proto->Stage11_CodeGen(tm, meta, ctx);
  }
}

/// [CHECKED]
auto spp::asts::FunctionPrototypeAst::AnalysingGnSubstitution()
  -> GenericSubstitution const* {
  return analysing_gn_substitution;
}

auto spp::asts::FunctionPrototypeAst::AnalysePendingGnSubstitutions(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Iterating while appending is deliberate, and is why the
  // substitutions are held in a list: analysing one instantiation
  // can instantiate this very prototype again (a generic function
  // that calls itself with different arguments), and a list's end
  // iterator stays valid across the append, so the new entry is
  // picked up by this same loop rather than waiting for the
  // template to come back around the queue.
  for (auto &sub : _GnSubstitutions) {
    // Left unmarked when no call has chosen it yet: one may still
    // (see "GenericSubstitution::IsRequired").
    if (sub.IsBodyAnalysed or not sub.IsRequired) { continue; }
    sub.IsBodyAnalysed = true;
    auto tm = sm.NewManagerAt(FromPtr(sub.WalkScope()));
    if (not sub.IsConcrete) { continue; }

    // Discard any scopes left under the instantiation's function
    // scope before its body is analysed (a default argument analysed
    // where the function is declared can leave one): the analysis
    // below builds the body's scopes in their place, in walk order.
    sub.ProtoScope()->Children.clear();
    tm.RestartWalk(FromPtr(tm.CurrentScope));

    // The instantiation was built from the signature alone
    // ("CloneSignature"), so it takes a copy of the template's
    // pristine body, made only for an instantiation analysed: with
    // each element of a closed pack ("xs.0") as the name of its
    // parameter ("xs#0", "PackElementCloneGuard").
    SPP_ASSERT(Source.OriginalImpl != nullptr);
    auto closed_packs = Map<spp::utils::InternedId, std::size_t>();
    if (auto const *const variadic = FnParamGroup->GetVariadicParam(); variadic != nullptr) {
      auto const *const pack = sub.ProtoScope()->FindVarSymbol(FromPtr(variadic->ExtractName().get()), true);
      if (pack != nullptr and pack->Pack.has_value() and not pack->Pack->Open) {
        closed_packs[variadic->ExtractName()->NameId()] = pack->Pack->Elements.size();
      }
    }
    if (closed_packs.empty()) { sub.Proto->Impl = AstClone(Source.OriginalImpl); }
    else {
      const auto _elements = PackElementCloneGuard(std::move(closed_packs));
      sub.Proto->Impl = AstClone(Source.OriginalImpl);
    }
    sub.Proto->_InstallLoweredImpl(tm);

    const auto _meta_guard = MetaGuard(meta, true);
    const auto _analysing = spp::utils::functions::ScopedAssign(analysing_gn_substitution, &sub);
    const auto _instantiated_from = analyse::errors::InstantiatedFromGuard(
      FromPtr(sub.OutermostRequest()->RequiredAt.get()));
    meta.ClearAssignmentTarget();

    sub.Proto->Stage7_AnalyseSemantics(tm, meta);

    tm.RestartWalk(FromPtr(sub.WalkScope()));
    tm.MoveToNextScope();
    meta.EnclosingFnScope = tm.CurrentScope;
    const auto _flow = memory_state::BodyFlow(*tm.CurrentScope);

    // A parameter stripped for being "Void" is still named by the
    // body, and still holds the template's own analysis, so every
    // template parameter's symbol starts initialized.
    for (auto const &param : FnParamGroup->Params) {
      for (auto const &name : param->ExtractNames()) {
        if (const auto sym = tm.CurrentScope->FindVarSymbol(FromPtr(name.get())); sym != nullptr) {
          memory_state::StateOf(*tm.CurrentScope, *sym).InitializedBy(*param);
        }
      }
    }

    sub.Proto->_CheckBodyMemory(tm, meta);

    _EnsureBuiltinRequirements(*sub.Proto, tm, meta, FromPtr(sub.OutermostRequest()->RequiredAt.get()));
  }
}

auto spp::asts::FunctionPrototypeAst::AnalyseAhead(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  IMPORT_UTILS;
  // Analysed already, by the walk or ahead of it.
  if (_Stage7 == _Stage7Progress::kAnalysedAhead or _Stage7 == _Stage7Progress::kDone) { return; }
  RaiseIf<SppCompTimeConstantError>(
    _Stage7 == _Stage7Progress::kAnalysing,
    ERR_ARGS(site));

  // The prototype's scope is the only child of its mock "sup" block's ("GenericSubstitution::ProtoScope"), so a walk
  // started there steps straight into it, as the stage 7 walk does. Nothing of the caller's metadata applies here.
  auto tm = sm.NewManagerAt(FromPtr(_Scope->Parent));
  auto own_meta = CompilerMetaData();
  own_meta.CurrentStage = CompilerStage::kAnalyseSemantics;
  own_meta.IsTestHarness = meta.IsTestHarness;
  Stage7_AnalyseSemantics(tm, own_meta);
  _Stage7 = _Stage7Progress::kAnalysedAhead;
}

auto spp::asts::FunctionPrototypeAst::_SkipIfAnalysedAhead(
  ScopeManager &sm) -> bool {
  // The scopes "AnalyseAhead" built are where this walk would
  // have built them, so it only has to step past them.
  if (_Stage7 != _Stage7Progress::kAnalysedAhead) { return false; }
  sm.MoveToNextScope();
  sm.SkipSubtree(*sm.CurrentScope);
  sm.MoveOutOfCurrentScope();
  _Stage7 = _Stage7Progress::kDone;
  return true;
}

auto spp::asts::FunctionPrototypeAst::_EnsureBuiltinRequirements(
  FunctionPrototypeAst const &sub_proto, ScopeManager &tm,
  CompilerMetaData &meta, Opt<Ast const&> at) -> void {
  IMPORT_UTILS;
  //
  if (sub_proto.BuiltinAnnotation == nullptr) { return; }

  // The builtin was resolved where the template was lowered (stage
  // 6), and the instantiation's implementation is a clone of it.
  auto const *const lowered = sub_proto.Impl->To<FunctionImplementationLoweredAst>();
  const auto err = Str("compiler_builtin instantiation was not lowered");
  if (lowered == nullptr or lowered->Builtin() == nullptr) { Ice(*sub_proto.Name, *tm.CurrentScope, err); }

  // The generics are what the instantiation bound, and the scope
  // manager is sitting inside the instantiation's own scope,
  // which is where those bindings live.
  auto const &builtin = *lowered->Builtin();
  if (not builtin.DropsGn.empty()) {
    const auto t_ast = TypeIdentifierAst::FromString(builtin.DropsGn);
    drop_utils::EnsureDropInstantiated(TypeRef::Of(*t_ast, *tm.CurrentScope), tm, meta, {}, at);
  }
  if (not builtin.VtableGns.first.empty()) {
    const auto concrete = TypeRef::Of(*TypeIdentifierAst::FromString(builtin.VtableGns.first), *tm.CurrentScope);
    const auto w = TypeRef::Of(*TypeIdentifierAst::FromString(builtin.VtableGns.second), *tm.CurrentScope);
    if (concrete.Symbol != nullptr and w.Symbol != nullptr and not concrete.Symbol->AsBound()->IsGn()) {
      dyn_dispatch::RequireVtableFor(concrete.WithoutConvention(), w.WithoutConvention(), tm, meta);
    }
  }
}

auto spp::asts::FunctionPrototypeAst::GetFfiSymbolName() const -> Opt<Str> {
  // The "symbol" argument of the "!ffi" annotation, when it is
  // a non-empty string literal; otherwise the function's own name,
  // which "symbol" only overrides.
  if (FfiAnnotation == nullptr) { return Nullopt; }
  const auto symbol_arg = FfiAnnotation->FnArgGroup->At("symbol");
  const auto symbol_literal = symbol_arg != nullptr ? symbol_arg->Val->To<StringLiteralAst>() : nullptr;
  auto symbol = symbol_literal != nullptr ? symbol_literal->CppVal() : Str();
  return symbol.empty() ? Name->Val : symbol;
}

auto spp::asts::FunctionPrototypeAst::OnceYieldType() const -> Shared<TypeAst> {
  return nullptr;
}

auto spp::asts::FunctionPrototypeAst::GetIntrinsicName() const -> Opt<Str> {
  if (BuiltinAnnotation == nullptr) { return Nullopt; }
  return BuiltinAnnotation->FnArgGroup->At("name")->Val->As<StringLiteralAst>()->CppVal();
}

auto spp::asts::FunctionPrototypeAst::GetLlvmFn() const -> Shared<codegen::LlvmFnWrapper> {
  return *_LlvmFn;
}

auto spp::asts::FunctionPrototypeAst::OwnerCtx() const -> codegen::LlvmCtx* {
  // Walk to the template this was substituted from, which is
  // what carries the stamp when this is an instantiation minted
  // after Stage10. "_NonGnImpl" is self-referential on a
  // prototype that is not one, which ends the walk.
  for (auto const *proto = this; proto != nullptr; proto = proto->_NonGnImpl) {
    if (proto->_OwnerCtx != nullptr) { return proto->_OwnerCtx; }
    if (proto->_NonGnImpl == proto) { break; }
  }
  return nullptr;
}

auto spp::asts::FunctionPrototypeAst::DetachLlvmFnSlot() -> void {
  // Break the slot shared with the prototype this was cloned
  // from, so this function gets its own llvm target.
  _LlvmFn = MakeShared<Shared<codegen::LlvmFnWrapper>>(nullptr);
}

auto spp::asts::FunctionPrototypeAst::PrintSignature(
  Str const &) const -> Str {
  SPP_STRING_START.append(Name->Val);
  SPP_STRING_APPEND(GnParamGroup);
  SPP_STRING_APPEND(FnParamGroup).append(" ");
  SPP_STRING_APPEND(TokArrow).append(" ");
  SPP_STRING_APPEND(ReturnType);
  SPP_STRING_END;
}

auto spp::asts::FunctionPrototypeAst::GetDeclarationScope() const -> Scope* {
  return _OwnGnSubstitution != nullptr ? _OwnGnSubstitution->ProtoScope() : GetAstScope();
}

auto spp::asts::FunctionPrototypeAst::GenericSubstitution::WalkScope() const -> Scope* {
  return OwnedScope.get();
}

auto spp::asts::FunctionPrototypeAst::GenericSubstitution::ProtoScope() const -> Scope* {
  return OwnedScope->Children[0].get();
}

auto spp::asts::FunctionPrototypeAst::GenericSubstitution::OutermostRequest() const
  -> GenericSubstitution const* {
  auto const *sub = this;
  while (sub->RequestedBy != nullptr and sub->RequestedBy->RequiredAt != nullptr) {
    sub = sub->RequestedBy;
  }
  return sub;
}

auto spp::asts::FunctionPrototypeAst::_CloneStateInto(
  FunctionPrototypeAst &ast, const bool with_body) const -> void {
  IMPORT_UTILS;
  ast._AnnotationInfo = _AnnotationInfo
    ? MakeUnique<annotation_utils::AnnotationInfo>(*_AnnotationInfo)
    : nullptr;
  // An instantiation built from the signature ("CloneSignature") takes the template's body only if it is analysed
  // ("AnalysePendingGnSubstitutions"), so it is not given a copy here.
  if (with_body) { ast.Source.OriginalImpl = AstClone(Source.OriginalImpl); }
  ast._Ctx = _Ctx;
  ast._Scope = _Scope;
  ast.AbstractAnnotation = AbstractAnnotation;
  ast.VirtualAnnotation = VirtualAnnotation;
  ast.TemperatureAnnotation = TemperatureAnnotation;
  ast.FfiAnnotation = FfiAnnotation;
  ast.ConvAnnotation = ConvAnnotation;
  ast.DeclaredAbi = DeclaredAbi;
  ast.BuiltinAnnotation = BuiltinAnnotation;
  ast.TestAnnotation = TestAnnotation;
  ast.InlineAnnotation = InlineAnnotation;
  ast.Visibility = Visibility;
  ast._LlvmFn = _LlvmFn;
  ast._Drops = _Drops;
  for (auto const &a : ast.Annotations) { a->SetAstCtx(ast); }
}

auto spp::asts::FunctionPrototypeAst::AddGnSubstitution(
  GenericSubstitution &&sub) -> GenericSubstitution& {
  // Store the scope for object persistence (and codegen), keyed
  // by the arguments that produced it, and point the instantiation
  // back at its own record.
  auto &filed = _GnSubstitutions.emplace_back(std::move(sub));
  _GnSubstitutionsById[filed.ArgsId] = &filed;
  filed.Proto->_OwnGnSubstitution = &filed;
  return filed;
}

auto spp::asts::FunctionPrototypeAst::RequireGnSubstitution(
  Opt<Ast const&> at, Opt<Scope&> in) const -> void {
  IMPORT_UTILS;
  const auto tmpl = GetNonGnImpl();
  const auto sub = _OwnGnSubstitution;
  if (tmpl == nullptr or sub == nullptr or sub->IsRequired) { return; }
  sub->IsRequired = true;
  // A call with no place in the source (generated) is shown as its text, so
  // that one is copied whole.
  static const auto stand_in = TypeIdentifierAst::FromString("$instantiated_here");
  const auto has_span = at.has_value() and at->PosStart() != 0 and at->PosEnd() > at->PosStart();
  sub->RequiredAt = not at.has_value() ? nullptr
    : has_span ? Shared<Ast const>(stand_in->WithSourceSpanAt(*at))
    : Shared<Ast const>(AstClone(ToPtr(at)));
  sub->RequiredIn = ToPtr(in);

  // The instantiation's body has not been analysed yet, and
  // nothing walks the ast to find it - a substitution is
  // registered against the template, wherever the template
  // happens to live, from wherever the call that produced it was
  // written. Record the template so the monomorphisation stage
  // comes back for it.
  monomorphization::EnqueueInstantiation(*tmpl);
}

auto spp::asts::FunctionPrototypeAst::FindGnSubstitution(
  analyse::scopes::TypeId const args_id) -> GenericSubstitution* {
  // Get the generic implementation for arguments of this identity.
  const auto it = _GnSubstitutionsById.find(args_id);
  return it != _GnSubstitutionsById.end() ? it->second : nullptr;
}

auto spp::asts::FunctionPrototypeAst::SetNonGnImpl(
  FunctionPrototypeAst &impl) -> void {
  _NonGnImpl = &impl;
}

auto spp::asts::FunctionPrototypeAst::GetNonGnImpl() const -> FunctionPrototypeAst* {
  return _NonGnImpl;
}

auto spp::asts::FunctionPrototypeAst::MarkAsAnnotation(
  AnnotationAst &definition) -> void {
  IMPORT_UTILS;
  // Mark this function prototype as an annotation, by adding the appropriate annotation to it.
  _AnnotationInfo = MakeUnique<annotation_utils::AnnotationInfo>();
  _AnnotationInfo->Definition = &definition;
}

auto spp::asts::FunctionPrototypeAst::GetAnnotationInfo() const -> analyse::utils::annotation_utils::AnnotationInfo* {
  return _AnnotationInfo.get();
}

auto spp::asts::FunctionPrototypeAst::_DeduceMockClsType() const -> Shared<TypeAst> {
  IMPORT_UTILS;
  //
  using generate::common_types::TupleType;

  // Extract the parameter types. A "self" parameter's type is a
  // bare "Self", its convention held apart, so it is put back.
  // "Self" stays as written: the mock's block reads it as its
  // "sup" block's owner once scopes exist (its stage 5).
  auto param_types = FnParamGroup->Params
    | genex::views::transform([](auto &&x) -> Shared<TypeAst> {
      const auto self_param = x->template To<FunctionParameterSelfAst>();
      return self_param != nullptr ? x->Type->WithConvention(AstClone(self_param->Conv)) : x->Type;
    })
    | genex::to<Vec>();
  const auto &return_type = ReturnType;

  // A method is called as its "self" is taken: by value FunMov, by "&mut self" FunMut. A module function, a static
  // method and a "&self" method are FunRef.
  auto const *const self_param = _Ctx->To<ModulePrototypeAst>() == nullptr ? FnParamGroup->GetSelfParam() : nullptr;
  return generate::common_types::FunTypeFor(
    PosStart(), self_param != nullptr ? ConvRank(FromPtr(self_param->Conv.get())) : 0,
    TupleType(PosStart(), std::move(param_types)), return_type);
}

auto spp::asts::FunctionPrototypeAst::_IsPureGn(
  ScopeManager &sm, LlvmCtx const &ctx) const
  -> Tup<bool, llvm::Type*, Vec<llvm::Type*>> {
  //
  IMPORT_UTILS;

  // A template, or a function generic over a pack it has not closed (a template's, or an instantiation forwarding one),
  // is generic as written: only the instantiation for each argument count has code to generate, and its types are not
  // lowered.
  const auto variadic_param = FnParamGroup->GetVariadicParam();
  const auto unbound_pack = variadic_param != nullptr and FfiAnnotation == nullptr;
  if (not GnParamGroup->Params.empty() or unbound_pack) { return {true, nullptr, {}}; }

  // Each type is read with "Self" as the enclosing type, by identity: code generation makes nothing, so every type it
  // names exists by now, and a lookup finds it.
  auto const &scope = *sm.CurrentScope;
  const auto enclosing_self = scope.FindEnclosingSelfType();
  const auto self_id = enclosing_self != nullptr ? scope.TypeIdOf(*enclosing_self) : nullptr;
  const auto read_type = [&](TypeAst const &written) {
    return TypeRef::Of(analyse::scopes::SubstituteSelfId(scope.TypeIdOf(written), self_id), scope);
  };

  // Convert the return and parameter types to LLVM types.
  const auto once_yield = OnceYieldType();
  const auto llvm_ret_type = codegen::GetLlvmTypeOf(read_type(once_yield != nullptr ? *once_yield : *ReturnType), ctx);

  // An instantiation has a parameter per element of its pack ("monomorphization::ExpandClosedPack"), so each
  // parameter lowers as its own type.
  auto llvm_param_types = FnParamGroup->GetNonSelfParams()
    | genex::views::transform([&](auto const &x) { return codegen::GetLlvmTypeOf(read_type(*x->Type), ctx); })
    | genex::to<Vec>();

  // For the self param, we add the pointer for "self", if "self"
  // is declared as "&self" or "&mut self". Otherwise, for the
  // value consumed, we add the value type.
  const auto self_param = FnParamGroup->GetSelfParam();
  if (self_param != nullptr) {
    if (self_param->Conv != nullptr) {
      const auto self_ptr_type = llvm::PointerType::get(*ctx.Context, 0);
      llvm_param_types.insert(llvm_param_types.begin(), self_ptr_type);
    }
    else {
      const auto self_val_type = codegen::GetLlvmTypeOf(
        read_type(*self_param->Type).WithoutConvention(), ctx);
      llvm_param_types.insert(llvm_param_types.begin(), self_val_type);
    }
  }

  // Past the generic checks above, every type is one an instance names, so each lowers: one that does not is a
  // generic the checks above missed.
  if (llvm_ret_type == nullptr or genex::any_of(llvm_param_types, [](auto const *x) { return x == nullptr; })) {
    Ice(*Name, *sm.CurrentScope, "a type in a non-generic signature did not lower");
  }
  return {false, llvm_ret_type, llvm_param_types};
}

auto spp::asts::FunctionPrototypeAst::AnalysePendingDefaults(
  ScopeManager &sm) -> void {
  // Parameter defaults are analysed here: after every module's
  // stage 6, and before any body.
  auto pending = std::move(_PendingDefaults);
  _PendingDefaults.clear();
  for (auto const &[proto, is_test_harness] : pending) {
    auto tm = sm.NewManagerAt(FromPtr(proto->GetAstScope()));
    auto meta = CompilerMetaData();
    meta.CurrentStage = CompilerStage::kAnalyseSemantics;
    meta.IsTestHarness = is_test_harness;
    for (auto const &p : proto->FnParamGroup->GetNonSelfParams()) {
      p->Stage6_PreAnalyseSemantics(tm, meta);
    }
  }
}

auto spp::asts::FunctionPrototypeAst::ClearPendingDefaults() -> void {
  _PendingDefaults.clear();
}

SPP_MOD_END
