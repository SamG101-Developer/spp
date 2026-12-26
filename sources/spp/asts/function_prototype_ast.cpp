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
import spp.analyse.utils.analyse_ahead;
import spp.analyse.utils.annotation_utils;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.fn_signatures;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.param_patterns;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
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
import spp.asts.function_parameter_optional_ast;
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
import spp.codegen.llvm_abi_signature;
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
use_alias(spp::analyse::utils::body_facts, BodyFacts);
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
  Shared<TypeAst> return_type,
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
  _Facts(MakeUnique<analyse::utils::body_facts::BodyFacts>()),
  _LlvmFn(nullptr),
  _OwnerCtx(nullptr),
  _AnnotationInfo(nullptr) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnParamGroup);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->Impl);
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
  return ReturnType.Written->PosEnd();
}

auto spp::asts::FunctionPrototypeAst::Clone() const -> Unique<Ast> {
  auto ast = CloneSignature();
  ast->Impl = AstClone(Impl);
  ast->_WrittenImpl = AstClone(_WrittenImpl);
  return ast;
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
  SPP_STRING_APPEND(ReturnType.Get()).append(" ");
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
    const auto abi_value = [&](TypeAst const &type, llvm::Type *const llvm_type) {
      if (not abi.IsForeign()) { return codegen::AbiValue{.Type = llvm_type}; }
      const auto ref = TypeRef::Of(sm.CurrentScope->TypeIdOf(type), *sm.CurrentScope);
      const auto what = codegen::CTypeProblem(ref, false, sm, ctx);
      if (what.has_value()) { Raise<SppFfiSignatureTypeError>(ERR_ARGS(*Name, type, *what)); }
      return codegen::AbiValue{
        .Type = llvm_type, .IsSigned = type_predicates::IsTypeSignedInteger(type, *sm.CurrentScope),
        .IsTransparent = codegen::IsTransparent(ref)};
    };
    auto abi_params = Vec<codegen::AbiValue>();
    for (auto const &[param, llvm_type] : genex::views::zip(FnParamGroup->Params, llvm_param_types)) {
      abi_params.emplace_back(abi_value(*param->Type.Get(), llvm_type));
    }
    auto signature = abi.SignatureOf(
      abi_params, abi_value(*ReturnType.Get(), codegen::DeclaredReturnType(llvm_ret_type, ctx)), *ctx.Module);
    const auto check_supported = [&](codegen::AbiPass const &pass, TypeAst const &type) {
      if (pass.How != codegen::AbiPass::Kind::Unsupported) { return; }
      Raise<SppFfiSignatureTypeError>(ERR_ARGS(*Name, type, "a c struct, which this target has no rule for yet"));
    };
    check_supported(signature.Ret, *ReturnType.Get());
    for (auto const &[param, pass] : genex::views::zip(FnParamGroup->Params, signature.Params)) {
      check_supported(pass, *param->Type.Get());
    }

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
    if (once_ramp) {
      const auto ramp_type = codegen::OnceRampType(llvm_ret_type, ctx);
      const auto buffer_type = llvm::PointerType::get(*ctx.Context, 0);
      signature.Ret = {.Value = ramp_type, .Declared = ramp_type};
      signature.Params.emplace_back(codegen::AbiPass{.Value = buffer_type, .Declared = buffer_type});
    }
    const auto llvm_fun_type = llvm::FunctionType::get(signature.ReturnType(), signature.ParamTypes(), false);

    // Shortcut for ffi functions: only ever one symbol
    // because of the C ABI compatibility. Enforced by the
    // generics ban too.
    if (ffi_symbol.has_value()) {
      if (const auto existing = ctx.Module->getFunction(*ffi_symbol); existing != nullptr) {
        *_LlvmFn = MakeShared<codegen::LlvmFnWrapper>(existing, signature);
        return *_LlvmFn;
      }
    }

    // LLVM renames a function given a name already taken (".1"), which would
    // hide two functions mangling alike behind working calls.
    const auto symbol = ffi_symbol.has_value() ? *ffi_symbol : codegen::mangle::MangleFnName(*sm.CurrentScope, *this);
    if (ctx.Module->getFunction(symbol) != nullptr) { Ice(*this, "two functions mangle to \"" + symbol + "\""); }
    const auto created_llvm_func = llvm::Function::Create(
      llvm_fun_type, llvm::Function::ExternalLinkage, symbol, ctx.Module.get());
    const auto func = MakeShared<codegen::LlvmFnWrapper>(created_llvm_func, signature);

    // Apply standard optimization flags for the function,
    // and read the inline annotation if its present. An s++
    // function never unwinds; a foreign one may (a C++ library
    // can throw), so it is marked for "ApplyFfiUnwindGuard"
    // to guard its calls rather than claimed not to.
    if (not ffi_symbol.has_value()) { func->Target->addFnAttr(llvm::Attribute::NoUnwind); }
    else { func->Target->addFnAttr(codegen::kFfiFnAttr); }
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
    if (ReturnType.Get()->IsNeverType()) {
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
        auto const *const conv = self_param != nullptr ? self_param->Conv.get() : param->Type.Get()->GetConvention();
        if (conv == nullptr) { return codegen::FnParamAttrs(); }
        const auto pointee_id = analyse::scopes::SubstituteSelfId(
          scope.TypeIdOf(*param->Type.Get()->WithoutConvention()), self_id);
        return codegen::BorrowParamAttrs(
          TypeRef::Of(pointee_id, scope), *conv == ConventionTag::MUT, self_param != nullptr, scope, ctx);
      })
      | genex::to<Vec>();
    codegen::ApplyFnAttrs(*func->Target, param_attrs, signature.ReturnsThroughPointer() ? 1 : 0);
    codegen::AddAbiAttrs(*func->Target, signature);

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
  analyse::utils::param_patterns::MoveIntoBody(*owned->FnParamGroup, owned->Impl->Members);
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

  // Create a new scope for the function prototype.
  auto scope_name = ScopeBlockName::FromParts(
    "function", {Name.get()}, PosStart());
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);

  // If there is a self parameter in a free function, throw
  // as error.
  RaiseIf<SppSelfIdentifierInvalidContextError>(
    _Ctx->To<ModulePrototypeAst>() and FnParamGroup->GetSelfParam() != nullptr,
    ERR_ARGS(*FnParamGroup->GetSelfParam()));

  // Generate the generic parameters and attributes of the
  // function.
  GnParamGroup->Stage2_GenTopLvlScopes(sm, meta);
}

auto spp::asts::FunctionPrototypeAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  const auto _scope_guard = sm.Enter(*this);
  for (auto const &a : Annotations) { a->Stage4_ResolveDeclarations(sm, meta); }
  GnParamGroup->Stage4_ResolveDeclarations(sm, meta);
}

auto spp::asts::FunctionPrototypeAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Analyse the signature before sup scopes are attached.
  const auto _scope_guard = sm.Enter(*this);
  for (auto const &a : Annotations) { a->Stage5_LoadSupScopes(sm, meta); }

  // Ensure overloads have the same visibility: the mock reads
  // the latest overload's, which this one is checked against
  // where it was written.
  if (Name and not Name->Val.starts_with('$')) {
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

  // What the parameters settle is the function's, read with the
  // rest of its body's facts when it is generated.
  {
    const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());
    FnParamGroup->Stage7_AnalyseSemantics(sm, meta);
  }
  param_patterns::CheckNames(*FnParamGroup, Impl->Members);
  ReturnType.ResolveKeepingSelf(sm, meta);

  // Ensure the function's return type does not have
  // a convention.
  common_errors::RequireNotBorrowed(*ReturnType.Get(), *ReturnType.Written, "function return type", sm);
}

auto spp::asts::FunctionPrototypeAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using generate::common_types_precompiled::SELF_VAR;

  // Perform conflict checking before standard semantic
  // analysis errors due to multiple possible prototypes.
  const auto _scope_guard = sm.Enter(*this);
  for (auto const &param : FnParamGroup->GetAllParams()) {
    param->Type.Analyse(sm, meta);
  }
  ReturnType.Analyse(sm, meta);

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
  // Done already, if a comp-time call needed it sooner ("AnalyseAhead").
  if (_Stage7 == analyse_ahead::Progress::kDone) { return; }
  _Stage7 = analyse_ahead::Progress::kRunning;
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _Facts.get());
  const auto _scope_guard = sm.Enter(*this);
  _AnalyseSignature(sm, meta);
  if (BuiltinAnnotation == nullptr and _CanHaveInstances(*sm.CurrentScope)) { _WrittenImpl = AstClone(Impl); }

  // The body, in its function's context ("_EnterBody"); what a kind of
  // function checks before ("_BeforeBody") and after ("_AfterBody").
  // Put back (the heavy fields too) when the body is done.
  {
    const auto _fn_guard = MetaGuard(meta, true);
    _EnterBody(sm, meta);
    meta.EnclosingFnCmp = TokCmp.get();
    _BeforeBody(sm, meta);
    Impl->Stage7_AnalyseSemantics(sm, meta);
    _AfterBody(sm, meta);
  }
  meta.EnclosingLoops.clear();
  _Stage7 = analyse_ahead::Progress::kDone;
}

auto spp::asts::FunctionPrototypeAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  const auto _scope_guard = sm.Enter(*this);
  const auto llvm_func = GetLlvmFn();
  const auto llvm_func_target = llvm_func != nullptr ? llvm_func->Target : nullptr;

  // An "@ffi" function is a declaration and will receive its implementation from the linker. Nothing needs to be
  // emitted into it.
  if (FfiAnnotation != nullptr) {
    ctx.Builder.ClearInsertionPoint();
    return nullptr;
  }

  // A template ("_IsPureGn" declined to declare it) or an uninstantiable signature. There is no llvm function to emit
  // into, so nothing here applies to it: not an entry block (which would be built parentless, and leak), not the
  // enclosing function meta data, and not the return type lookup, which a template's return type need not even
  // satisfy. Only its instantiations have bodies, and those are emitted below.
  if (llvm_func_target == nullptr) {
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
    meta.Facts = _Facts.get();
    _EmitPrologue(sm, meta, ctx);
    FnParamGroup->Stage11_CodeGen(sm, meta, ctx);
    GnParamGroup->Stage11_CodeGen(sm, meta, ctx);
    _EnterBody(sm, meta);
    if (OnceYieldType() != nullptr) { meta.EnclosingFnKind = meta::FnKind::kOnce; }
    meta.TemporaryBase = codegen::TemporaryDepth(ctx);
    _EmitBody(sm, meta, ctx);
    _EmitEpilogue(*entry_bb, sm, meta, ctx);
    VALIDATE_LLVM;
  }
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
  codegen::EmitOwnedDrops(*sm.CurrentScope, _Facts->End, *this, sm, meta, ctx);
  if (not ctx.Builder.GetInsertBlock()->hasTerminator()) { codegen::EmitFnReturn(nullptr, ctx); }
}

auto spp::asts::FunctionPrototypeAst::_EnterBody(
  ScopeManager &sm, CompilerMetaData &meta) const -> void {
  IMPORT_UTILS;
  // The return type by its qualified name, keeping what was written: its text (errors point at it) and its convention
  // (a symbol's name has none).
  auto const &ret = ReturnType.Get();
  const auto named = sm.CurrentScope->FindTypeSymbol(*ret)->FqName()
    ->WithSourceSpanOf(*ret)->WithConvention(AstClone(ret->GetConvention()));
  auto ret_type = self_type::SubstituteSelf(
    *named, FromPtr(sm.CurrentScope->FindEnclosingSelfType().get()), *sm.CurrentScope, sm, meta);
  meta.EnterFn(FromPtr(TokFun.get()), std::move(ret_type), ret, *sm.CurrentScope);
}

auto spp::asts::FunctionPrototypeAst::_BeforeBody(
  ScopeManager &, CompilerMetaData &) -> void {
}

auto spp::asts::FunctionPrototypeAst::Facts() const -> BodyFacts* {
  return _Facts.get();
}

auto spp::asts::FunctionPrototypeAst::_AfterBody(
  ScopeManager &, CompilerMetaData &) -> void {
}

auto spp::asts::FunctionPrototypeAst::_AnalyseSignature(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  for (auto const &a : Annotations) { a->Stage7_AnalyseSemantics(sm, meta); }

  // Each parameter and the return hold a value of their types (a borrow, of what it borrows), judged as written; an
  // instance's substituted ones are judged where its arguments are chosen (the call).
  if (ReturnType.InstanceId() == nullptr) {
    for (auto const &param : FnParamGroup->GetAllParams()) {
      auto const &type = param->Type;
      common_errors::RequireHoldableByValue(
        *type.Get(), *type.Written, "parameter", *sm.CurrentScope, meta, false, FromPtr(type.Written.get()));
    }
    common_errors::RequireHoldableByValue(
      *ReturnType.Get(), *ReturnType.Written, "return value", *sm.CurrentScope, meta);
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
    if (not type_predicates::IsTypeVoid(ReturnType.In(*sm.CurrentScope), *sm.CurrentScope)) {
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
  const auto body = param_patterns::FirstWritten(Impl->Members);
  RaiseIf<SppEmptyBodyRequiredError>(
    FfiAnnotation != nullptr and body.has_value(),
    ERR_ARGS(
      *FfiAnnotation, *body, "an '!ffi' function", "the linker resolves the implementation from C"));

  // An abstract function body is never ran (unreachable)
  // so must be empty.
  RaiseIf<SppEmptyBodyRequiredError>(
    AbstractAnnotation != nullptr and body.has_value(),
    ERR_ARGS(
      *AbstractAnnotation, *body, "an '!abstract_method' method", "abstract methods aren't callable"));

  // An instance's defaults, against its own types; a declared
  // function's are done ("AnalysePendingDefaults").
  if (_NonGnImpl != this) {
    for (auto *const param : FnParamGroup->GetOptionalParams()) { param->AnalyseDefault(sm, meta); }
  }
  GnParamGroup->Stage7_AnalyseSemantics(sm, meta);

  // Note: the !compiler_builtin lowered-implementation swap
  // now happens in Stage6_PreAnalyseSemantics, so that the
  // lowered comptime body is available to dependent comp-time
  // calls regardless of definition order.
}

auto spp::asts::FunctionPrototypeAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  const auto _scope_guard = sm.Enter(*this);

  // Check the memory for the parameter group and implementation.
  {
    const auto _meta_guard = MetaGuard(meta, true);
    const auto _flow = memory_state::BodyFlow(*sm.CurrentScope);
    _CheckBodyMemory(sm, meta);
  }

  // What the function's own scope holds - its parameters and
  // its generic parameters - which can be named anywhere in
  // it, for an editor offering names.
  if (lsp::resolution_index::IsEnabled()) {
    lsp::resolution_index::RecordScopeOf(*this, sm);
  }
}

auto spp::asts::FunctionPrototypeAst::_CheckBodyMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  meta.Facts = _Facts.get();

  // The body's context, as in stages 7 and 11: the early-exit drops
  // stop at its scope, and a "ret" carries out what its type holds.
  _EnterBody(sm, meta);
  FnParamGroup->Stage8_CheckMemory(sm, meta);

  // Calling a coroutine stores its parameters and parks before the
  // body runs, so one dropped unresumed is destroyed there.
  if (IsCoroutine()) { _Facts->OwnedAtStart = drop_utils::OwnedAtSuspend(*this, sm, meta); }
  Impl->Stage8_CheckMemory(sm, meta);

  // A function whose body is not written in S++ is exempt: an
  // intrinsic is implemented by code generation, an ffi function
  // by a foreign library, and an abstract method by whoever
  // overrides it. There is no body that could have consumed the
  // parameters, so there is nothing to hold to the rule.
  if (BuiltinAnnotation == nullptr and FfiAnnotation == nullptr and AbstractAnnotation == nullptr
    and not Impl->Diverges(sm, meta)) {
    _Facts->End = drop_utils::EndRegion(*sm.CurrentScope, *Impl, sm, meta);
  }
}

auto spp::asts::FunctionPrototypeAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Create the declaration, but not the definition, of the
  // function. This allows for order-agnostic behaviour.
  const auto _scope_guard = sm.Enter(*this);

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
    auto tm = sm.NewManagerAt(FromPtr(sub.Proto->_Scope));
    sub.Proto->GenerateLlvmDeclaration(tm, ctx);
  }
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
    auto tm = sm.NewManagerAt(FromPtr(sub.Proto->_Scope));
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
    if (not sub.IsConcrete) { continue; }
    auto tm = sm.NewManagerAt(FromPtr(sub.Proto->_Scope));

    // The instantiation was built from the signature alone
    // ("CloneSignature"), so it takes a copy of the template's
    // body as written, made only for an instantiation analysed: with
    // each element of a closed pack ("xs.0") as the name of its
    // parameter ("xs#0", "PackElementCloneGuard"). A builtin's is
    // lowered instead.
    auto closed_packs = Map<spp::utils::InternedId, std::size_t>();
    if (auto const *const variadic = FnParamGroup->GetVariadicParam(); variadic != nullptr) {
      auto const *const pack = tm.CurrentScope->FindVarSymbol(FromPtr(variadic->ExtractName().get()), true);
      if (pack != nullptr and pack->Pack.has_value() and not pack->Pack->Open) {
        closed_packs[variadic->ExtractName()->NameId()] = pack->Pack->Elements.size();
      }
    }
    if (BuiltinAnnotation != nullptr) { sub.Proto->_InstallLoweredImpl(tm); }
    else {
      SPP_ASSERT(_WrittenImpl != nullptr);
      const auto _elements = PackElementCloneGuard(std::move(closed_packs));
      sub.Proto->Impl = AstClone(_WrittenImpl);
    }

    const auto _meta_guard = MetaGuard(meta, true);
    const auto _analysing = spp::utils::functions::ScopedAssign(analysing_gn_substitution, &sub);
    const auto _instantiated_from = analyse::errors::InstantiatedFromGuard(
      FromPtr(sub.OutermostRequest()->RequiredAt.get()));
    meta.ClearAssignmentTarget();

    sub.Proto->Stage7_AnalyseSemantics(tm, meta);

    const auto _scope_guard = tm.Enter(*sub.Proto);
    const auto _flow = memory_state::BodyFlow(*tm.CurrentScope);

    // A parameter stripped for being "Void" is still named by the
    // body, and still holds the template's own analysis, so every
    // template parameter's symbol starts initialized.
    for (auto const &param : FnParamGroup->Params) {
      if (const auto sym = tm.CurrentScope->FindVarSymbol(FromPtr(param->ExtractName().get())); sym != nullptr) {
        memory_state::StateOf(*tm.CurrentScope, *sym).InitializedBy(*param);
      }
    }

    sub.Proto->_CheckBodyMemory(tm, meta);

    _EnsureBuiltinRequirements(*sub.Proto, tm, meta, FromPtr(sub.OutermostRequest()->RequiredAt.get()));
  }
}

auto spp::asts::FunctionPrototypeAst::AnalyseAhead(
  Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void {
  IMPORT_UTILS;
  analyse_ahead::AnalyseAhead(
    _Stage7, site, FromPtr(_Scope), sm, meta,
    [this](ScopeManager &own_sm, CompilerMetaData &own_meta) { Stage7_AnalyseSemantics(own_sm, own_meta); });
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
  const auto symbol_arg = FfiAnnotation->Arg("symbol");
  const auto symbol_literal = symbol_arg != nullptr ? symbol_arg->Val->To<StringLiteralAst>() : nullptr;
  auto symbol = symbol_literal != nullptr ? symbol_literal->CppVal() : Str();
  return symbol.empty() ? Name->Val : symbol;
}

auto spp::asts::FunctionPrototypeAst::OnceYieldType() const -> Shared<TypeAst> {
  return nullptr;
}

auto spp::asts::FunctionPrototypeAst::GetIntrinsicName() const -> Opt<Str> {
  if (BuiltinAnnotation == nullptr) { return Nullopt; }
  return BuiltinAnnotation->Arg("name")->Val->As<StringLiteralAst>()->CppVal();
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
  SPP_STRING_APPEND(ReturnType.Get());
  SPP_STRING_END;
}

auto spp::asts::FunctionPrototypeAst::GenericSubstitution::OutermostRequest() const
  -> GenericSubstitution const* {
  auto const *sub = this;
  while (sub->RequestedBy != nullptr and sub->RequestedBy->RequiredAt != nullptr) {
    sub = sub->RequestedBy;
  }
  return sub;
}

auto spp::asts::FunctionPrototypeAst::_CanHaveInstances(
  Scope const &scope) const -> bool {
  // An instantiation is not a template of any more.
  return _OwnGnSubstitution == nullptr
    and (not GnParamGroup->Params.empty() or FnParamGroup->GetVariadicParam() != nullptr
      or scope.FindEnclosingSelfType() != nullptr);
}

auto spp::asts::FunctionPrototypeAst::_CloneStateInto(
  FunctionPrototypeAst &ast) const -> void {
  IMPORT_UTILS;
  ast._AnnotationInfo = _AnnotationInfo
    ? MakeUnique<annotation_utils::AnnotationInfo>(*_AnnotationInfo)
    : nullptr;
  ast.ReturnType = ReturnType.Clone();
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
  Opt<Ast const&> at) const -> void {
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
      // Copies, as the mock's block analyses them in place.
      return self_param != nullptr
        ? x->Type.Written->WithConvention(AstClone(self_param->Conv))
        : AstCloneShared(x->Type.Written);
    })
    | genex::to<Vec>();

  // A method is called as its "self" is taken: by value FunMov, by "&mut self" FunMut. A module function, a static
  // method and a "&self" method are FunRef.
  auto const *const self_param = _Ctx->To<ModulePrototypeAst>() == nullptr ? FnParamGroup->GetSelfParam() : nullptr;
  return generate::common_types::FunTypeFor(
    PosStart(), self_param != nullptr ? ConvRank(FromPtr(self_param->Conv.get())) : 0,
    TupleType(PosStart(), std::move(param_types)), AstCloneShared(ReturnType.Written));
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
  const auto llvm_ret_type = codegen::GetLlvmTypeOf(
    read_type(once_yield != nullptr ? *once_yield : *ReturnType.Get()), ctx);

  // An instantiation has a parameter per element of its pack ("monomorphization::ExpandClosedPack"), so each
  // parameter lowers as its own type.
  auto llvm_param_types = FnParamGroup->GetNonSelfParams()
    | genex::views::transform([&](auto const &x) { return codegen::GetLlvmTypeOf(read_type(*x->Type.Get()), ctx); })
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
        read_type(*self_param->Type.Get()).WithoutConvention(), ctx);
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
    for (auto *const param : proto->FnParamGroup->GetOptionalParams()) { param->AnalyseDefault(tm, meta); }
  }
}

auto spp::asts::FunctionPrototypeAst::ClearPendingDefaults() -> void {
  _PendingDefaults.clear();
}

auto spp::asts::FunctionPrototypeAst::_ScopeSlot() -> Scope** {
  return &_Scope;
}

SPP_MOD_END
