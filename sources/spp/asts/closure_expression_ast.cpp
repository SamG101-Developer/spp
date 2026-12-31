module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.closure_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.param_patterns;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_join;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.class_implementation_ast;
import spp.asts.class_prototype_ast;
import spp.asts.closure_expression_capture_ast;
import spp.asts.closure_expression_capture_group_ast;
import spp.asts.closure_expression_parameter_and_capture_group_ast;
import spp.asts.convention_ast;
import spp.asts.expression_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.gen_expression_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.asts.utils.visibility;
import spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_debug;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.per_compile;
import spp.utils.uid;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, BumpScopeLinkageGeneration);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Each minted closure type's function type, by the type's name
  /// ("ClosureExpressionAst::MockFnType").
  static auto MockFnTypes() -> Map<Str, Shared<TypeAst>>&;
}

auto spp::asts::MockFnTypes() -> Map<Str, Shared<TypeAst>>& {
  static auto types = spp::utils::PerCompile<Map<Str, Shared<TypeAst>>>();
  return *types;
}

SPP_MOD_BEGIN
spp::asts::ClosureExpressionAst::ClosureExpressionAst(
  decltype(Tok) &&tok,
  decltype(PcGroup) &&pc_group,
  decltype(TokArrow) &&tok_arrow,
  decltype(ReturnType) return_type,
  decltype(Body) &&body) :
  Tok(std::move(tok)),
  PcGroup(std::move(pc_group)),
  TokArrow(std::move(tok_arrow)),
  ReturnType(std::move(return_type)),
  Body(std::move(body)) {
  using lex::SppTokenType;
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(
    this->Tok, SppTokenType::KW_FUN, "fun", this->PcGroup != nullptr ? this->PcGroup->PosStart() : 0);
}

spp::asts::ClosureExpressionAst::~ClosureExpressionAst() = default;

auto spp::asts::ClosureExpressionAst::PosStart() const -> std::size_t {
  // Use the "cor" token if present, otherwise the pc group.
  return Tok ? Tok->PosStart() : PcGroup->PosStart();
}

auto spp::asts::ClosureExpressionAst::PosEnd() const -> std::size_t {
  // Use the body.
  return Body->PosEnd();
}

auto spp::asts::ClosureExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ClosureExpressionAst>(
    AstClone(Tok),
    AstClone(PcGroup),
    AstClone(TokArrow),
    AstCloneShared(ReturnType),
    AstClone(Body));
}

auto spp::asts::ClosureExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  if (Tok->TokenType != lex::SppTokenType::KW_FUN) { SPP_STRING_APPEND(Tok).append(" "); }
  SPP_STRING_APPEND(PcGroup).append(" ");
  SPP_STRING_APPEND(TokArrow).append(TokArrow ? " " : "");
  SPP_STRING_APPEND(ReturnType).append(ReturnType ? " " : "");
  SPP_STRING_APPEND(Body);
  SPP_STRING_END;
}

auto spp::asts::ClosureExpressionAst::HasBorrowedCaptures() const -> bool {
  // Whether any capture is a borrow rather than a move. Both groups always exist (made empty when not written).
  return genex::any_of(PcGroup->CaptureGroup->Captures, [](auto const &cap) { return cap->Conv != nullptr; });
}

auto spp::asts::ClosureExpressionAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Todo: coroutine closures need the generator state that
  //  "CoroutinePrototypeAst" sets up; until then they are refused.
  RaiseIf<SppFeatureNotYetSupportedError>(
    Tok != nullptr and Tok->TokenType == lex::SppTokenType::KW_COR,
    ERR_ARGS(NotYetSupportedFeature::CoroutineClosure, *this, *Tok));

  param_patterns::MoveIntoBody(*PcGroup->ParamGroup, Body);
  {
    const auto _meta_guard = MetaGuard(meta, true);
    PcGroup->Analyse(sm, meta);

    // The scope for the parameters and captures.
    // Todo: It is parented at the module (below) to prevent
    //  locals leakage. But does this pull in module constants
    //  still? Potentially need to route in the topmost global
    //  scope? Add unit tests.
    auto outer_name = ScopeBlockName::FromParts(
      "closure-outer", {}, PcGroup->PosStart());
    const auto _outer_guard = sm.Open(std::move(outer_name), *PcGroup);
    PcGroup->AnalyseOwnSymbols(sm, meta);
    if (auto const *const block = Body->To<InnerScopeExpressionAst>(); block != nullptr) {
      param_patterns::CheckNames(*PcGroup->ParamGroup, block->Members);
    }

    const auto inherited_type_generics = sm.CurrentScope->GetAllTypeSymbols()
      | genex::views::filter([](auto const &sym) { return sym->IsGn(); })
      | genex::to<Vec>();

    // Not one hidden here by a parameter, a capture or a local of its name. The
    // name is looked up afresh, as the symbol's own is stamped as the generic.
    const auto is_seen = [&sm](VariableSymbol const &sym) {
      return sm.CurrentScope->FindVarSymbol(*IdentifierAst::OfNameId(sym.Name->NameId())) == &sym;
    };
    const auto inherited_comp_generics = sm.CurrentScope->GetAllVarSymbols()
      | genex::views::filter([&is_seen](auto const &sym) { return sym->IsGn() and is_seen(*sym); })
      | genex::to<Vec>();

    // "Self" is inherited for the same reason the generics are. The scope this
    // closure gets is re-parented to the module below, which cuts it off from
    // the method the closure was written in - so a body or a return type
    // naming "Self" would find no symbol for it. Taken here, while the parent
    // chain still reaches the method.
    const auto inherited_self = sm.CurrentScope->FindSelfSymbol();

    // Update the meta args with the closure information for
    // body analysis; the heavy guard above puts the enclosing
    // function's back.
    meta.EnclosingFnScope = sm.CurrentScope;

    // Everything the closure inherits goes in before anything is analysed against it. The scope is re-parented to the
    // module above, so a name only reaches the closure if it is put here: the outer scope, where the return type is
    // read again ("RetStatementAst"), as well as the body inside it.
    if (inherited_self != nullptr) {
      sm.CurrentScope->AddTypeSymbol(inherited_self->SharedFromThis<TypeSymbol>());
    }
    for (auto const &type_generic_sym : inherited_type_generics) {
      sm.CurrentScope->AddTypeSymbol(type_generic_sym->SharedFromThis<TypeSymbol>());
    }
    for (auto const &comp_generic_sym : inherited_comp_generics) {
      sm.CurrentScope->AddVarSymbol(comp_generic_sym->SharedFromThis<VariableSymbol>());
    }
    sm.CurrentScope->LexicalParent = sm.CurrentScope->Parent;
    sm.CurrentScope->Parent = sm.CurrentScope->GetParentModule();
    BumpScopeLinkageGeneration();

    auto scope_name = ScopeBlockName::FromParts(
      "closure-inner", {}, PosStart());
    const auto _inner_guard = sm.Open(std::move(scope_name), *this);
    meta.EnterFn(FromPtr(Tok.get()), nullptr, nullptr, *meta.EnclosingFnScope);

    // A declared return type is seeded here, so that a "ret"
    // in the body is checked against it and coerced into it -
    // the same path a subroutine's body takes.
    // The written type is what an error about it points at: the analysed one may be rebuilt ("Self" replaced).
    auto declared_ret = Shared<TypeAst>();
    if (ReturnType != nullptr) {
      declared_ret = type_resolution::AnalyseWrittenType(*ReturnType, sm, meta);
      common_errors::RequireHoldableByValue(*declared_ret, *ReturnType, "return value", *sm.CurrentScope, meta);
      meta.EnclosingFnRetType = declared_ret;
      meta.EnclosingFnSourceRetType = ReturnType;
    }

    // A closure that is defined inside of a loop cannot touch
    // the loop with "exit"/"skip" as it's not actually running
    // in the loop. Prevent this by clearing loop info.
    meta.EnclosingLoops.clear();

    // Prevent the body inheriting external assignments (as the memory check
    // does): its value is not the one assigned, but goes where its declared
    // return type says.
    meta.ClearAssignmentTarget();
    meta.AssignmentTargetType = declared_ret;

    // With no written return type, the "ret"s agree on one, as a
    // "case"'s branches do ("type_join::TypeJoin"), and so does the
    // body's own value when it can finish without one. A coroutine
    // closure's "gen"s agree on its yield type the same way.
    auto ret_join = type_join::TypeJoin();
    const auto infers_ret = ReturnType == nullptr;
    const auto is_cor = Tok->TokenType == lex::SppTokenType::KW_COR;
    meta.ClosureRetJoin = infers_ret ? &ret_join : nullptr;

    // Analyse the body of the closure.
    Body->Analyse(sm, meta);
    if (infers_ret and is_cor and not ret_join.Empty()) {
      // The generator yields the agreed type, and each "gen" is
      // resolved against it where it is written.
      const auto agreed = ret_join.Solve();
      auto gen_type = generate::common_types::GenType(PosStart(), agreed.Type);
      gen_type->Analyse(sm, meta);
      meta.EnclosingFnRetType = gen_type;
      meta.EnclosingFnSourceRetType = agreed.Type;
      for (auto const &value : ret_join.Values()) {
        auto tm = sm.NewManagerAt(FromPtr(const_cast<Scope*>(value.TypeScope)));
        const_cast<GenExpressionAst*>(value.Site->To<GenExpressionAst>())->ResolveYield(
          gen_type, value.Type, tm, meta);
      }
    }
    else if (infers_ret and not ret_join.Empty()) {
      if (not Body->Diverges(sm, meta)) {
        auto const *const block = Body->To<InnerScopeExpressionAst>();
        auto const *const final_member = block != nullptr ? block->FinalMember() : nullptr;
        ret_join.Give(
          final_member != nullptr ? *static_cast<Ast const*>(final_member) : *static_cast<Ast const*>(Body.get()),
          Body->InferType(sm, meta), *sm.CurrentScope, false);
      }
      const auto agreed = ret_join.Solve();
      ret_join.InstantiateFnValues(agreed, sm, meta);
      meta.EnclosingFnRetType = agreed.Diverges
        ? generate::common_types_precompiled::NeverAt(PosStart())
        : agreed.Type;
    }
    const auto ret_type = meta.EnclosingFnRetType != nullptr
      ? meta.EnclosingFnRetType
      : Body->InferType(sm, meta);
    ret_type->Analyse(sm, meta);
    meta.Facts->Closures.Set(*this, {.RetType = ret_type});

    if (declared_ret != nullptr) {
      // The body's own value is checked as a "ret"'s is, where the body
      // reaches its end and the closure gives one.
      const auto declared = TypeRef::Of(*declared_ret, *sm.CurrentScope);
      const auto body_type = Body->InferType(sm, meta);
      auto const *const block = Body->To<InnerScopeExpressionAst>();
      auto const *const last = block != nullptr ? block->FinalMember() : nullptr;
      RaiseIf<SppTypeMismatchError>(
        not type_predicates::IsTypeVoid(declared, *sm.CurrentScope) and not Body->Diverges(sm, meta)
        and not type_compare::Assignable(
          declared, TypeRef::Of(*body_type, *sm.CurrentScope), *sm.CurrentScope, *sm.CurrentScope),
        ERR_ARGS(
          *ReturnType, *declared_ret,
          last != nullptr ? *static_cast<Ast const*>(last) : *static_cast<Ast const*>(Body.get()), *body_type));

      // A function named as the body's value stands for the
      // overload the declared return type asks for.
      fn_values::InstantiateFnValue(
        Body->InferTypeRef(sm, meta), TypeRef::Of(*declared_ret, *sm.CurrentScope), sm, meta);
    }

    // The return type is inferred rather than declared, so it
    // never passes through the function prototype's return type
    // borrow check.
    if (Tok->TokenType == lex::SppTokenType::KW_FUN) {
      common_errors::RequireNotBorrowed(*ret_type, *this, "function return type", sm);
    }
  }

  // Minted last, because the functional type it superimposes is
  // not known until the body has given up its return type.
  meta.Facts->Closures.Edit(*this).Type = _MakeMockType(sm, meta);
}

auto spp::asts::ClosureExpressionAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  {
    const auto _meta_guard = MetaGuard(meta, true);
    auto &written_in = *sm.CurrentScope;
    PcGroup->CheckMemory(sm, meta);

    // The parameters and captures are in "closure-outer", and
    // that is the closure's function scope. A "ret" in the body
    // walks up to and including it, so the parameters in it have
    // to be consumed by then.
    const auto _outer_guard = sm.Enter(*PcGroup);
    const auto outer_scope = sm.CurrentScope;

    // The flow starts before the parameters and captures are
    // initialised, so they are given their values in it like any
    // other symbol in a body. "closure-outer"'s parent is the
    // module, so without it they had no flow to go to.
    const auto _flow = memory_state::BodyFlow(*outer_scope);
    PcGroup->CheckOwnSymbolsMemory(written_in, sm, meta);
    meta.EnclosingFnScope = outer_scope;
    meta.DefaultValueScope = nullptr;

    // Prevent the body inheriting external assignments.
    meta.ClearAssignmentTarget();

    // Check the memory of the body of the closure. A "ret" inside
    // it leaves the closure, not the function the closure is written
    // in, so the drops it collects stop at the closure's own scope.
    // The body's value (an expression body, a block's final value)
    // is returned as surely as a "ret" returns one, so it is checked
    // as one is: into the return, as the closure's return type, so
    // a coroutine made from a capture is known to leave with it.
    // One made by an "async" hands its value to the future, which
    // holds what it borrows until it is awaited: that is no return.
    const auto _inner_guard = sm.Enter(*this);
    {
      const auto _body_guard = MetaGuard(meta);
      const auto held = memory_state::HeldValue::Leaving(*sm.CurrentScope, *Body);
      if (not meta.Facts->SourceOf(*this).has_value()) {
        meta.Value = &held;
        meta.EnclosingFnRetType = meta.Facts->Closures.Of(*this).RetType;
      }
      Body->CheckMemory(sm, meta);
    }

    // An expression body ("|caps g| g") is the value returned, so it is moved
    // out as a "ret" moves its value; a block moves out its own final value.
    const auto diverges = Body->Diverges(sm, meta);
    if (Body->To<InnerScopeExpressionAst>() == nullptr and not diverges) {
      mem_utils::ValidateSymbolMemory(*Body, *Body, sm, meta);
    }

    // A body that falls off its end drops what its parameters still
    // own there, as a function's does.
    meta.Facts->Ends.Set(
      *this, diverges ? Vec<drop_utils::OwnedValue>() : drop_utils::EndRegion(*outer_scope, *Body, sm, meta));
  }
}

auto spp::asts::ClosureExpressionAst::_BuildDropCaptures(
  llvm::Function &closure_fn, llvm::StructType *env_ty,
  ScopeManager &sm, CompilerMetaData &meta,
  codegen::LlvmCtx &ctx) const -> llvm::Function* {
  IMPORT_UTILS;
  // Only what is captured by value is owned by the environment; a borrow
  // owns nothing, and a value needing no drop leaves nothing to do. So a
  // closure with neither has no destructor at all.
  auto owned = Vec<Pair<unsigned, TypeRef>>();
  for (auto const &[i, capture] : PcGroup->CaptureGroup->Captures | genex::views::enumerate) {
    if (capture->Conv != nullptr) { continue; }
    const auto cap_ref = TypeRef::Of(*capture->InferType(sm, meta), *sm.CurrentScope);
    if (drop_utils::NeedsDrop(cap_ref, sm, meta)) { owned.emplace_back(codegen::ClosureEnvCaptureIndex(i), cap_ref); }
  }
  if (owned.empty()) { return nullptr; }

  // "void(ptr env)", beside the closure in its module, dropping the
  // owned captures in reverse order, as a type drops its fields. A
  // closure is dropped through its function type, which says nothing
  // of what it captured, so its environment's header points here.
  const auto drop_fn = llvm::Function::Create(
    codegen::DropFnType(ctx), llvm::Function::InternalLinkage,
    closure_fn.getName() + ".drop_captures", closure_fn.getParent());
  codegen::StampCfiClosureEnvDrop(*drop_fn);

  // Made by the compiler, so artificial in the debug info, at line 0. The
  // enclosing function's location is put back after.
  const auto guard = llvm::IRBuilderBase::InsertPointGuard(ctx.Builder);
  codegen::BeginFnBody(ctx, *drop_fn, 0);
  for (auto const &[index, cap_ref] : owned | genex::views::reverse) {
    const auto field = ctx.Builder.CreateStructGEP(env_ty, drop_fn->getArg(0), index, "closure.drop.capture");
    codegen::EmitDrop(cap_ref, field, sm, meta, ctx);
  }
  ctx.Builder.CreateRetVoid();
  return drop_fn;
}

auto spp::asts::ClosureExpressionAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  IMPORT_UTILS_AND_UID;
  // Strategy: build an "environment" struct for the closure,
  // with fields for captures. The safety is already guaranteed
  // by semantic analysis.
  // Todo: Add LLVM attributes to pointer types for optimizations (unique, nonnull, etc).
  auto capture_tys = Vec<llvm::Type*>{};

  // For each capture, determine its type symbol and add it to
  // the environment's fields list. This uses a "C" layout as it
  // is just done in order, no index map. TODO: spp layout. A
  // borrowed capture holds a pointer, typed as the body reads it
  // back (the bare symbol gave a "&U32" a 4-byte slot for 8).
  for (auto const &capture : PcGroup->CaptureGroup->Captures) {
    const auto cap_ty = capture->InferType(sm, meta);
    capture_tys.emplace_back(
      codegen::GetLlvmTypeOf(TypeRef::Of(*cap_ty, *sm.CurrentScope), ctx));
  }
  const auto closure_env_ty = codegen::ClosureEnvType(
    capture_tys, "closure.env_type.", ctx);

  // Build a new function that the body of the closure is built into.
  // It needs a variable binding at the top (ie allow "let a = env.a";
  // function sig is "(env: $ClosureX, ...params: Params) -> RetType").
  auto llvm_param_types = PcGroup->ParamGroup->GetAllParams()
    | genex::views::transform([&](auto const &param) {
      return codegen::GetLlvmTypeOf(param->Type.In(*sm.CurrentScope), ctx);
    })
    | genex::to<Vec>();
  llvm_param_types.insert(llvm_param_types.begin(), ctx.Builder.getPtrTy());
  auto const &ret_type = meta.Facts->Closures.Of(*this).RetType;
  const auto llvm_ret_ty = codegen::DeclaredReturnType(
    codegen::GetLlvmTypeOf(TypeRef::Of(*ret_type, *sm.CurrentScope), ctx), ctx);

  // A "..a: T" parameter is never C varargs, as for a function: the call passes the trailing arguments as one tuple,
  // through a fixed-arity type.
  const auto llvm_fn_ty = llvm::FunctionType::get(llvm_ret_ty, llvm_param_types, false);

  // The closure body has internal linkage, so it cannot be declared
  // into a second module the way an external symbol can - it has to
  // be created in the module that takes its address, which is the
  // one the enclosing function belongs to rather than "ctx.Module".
  //
  // It is named after the function it is written inside of, like:
  // "run_server::{closure#0}", numbered in the order that function's
  // closures are generated, so the name is the same every build.
  auto *const emission_module = ctx.Module.get();
  const auto enclosing = ctx.Builder.GetInsertBlock() != nullptr
    ? ctx.Builder.GetInsertBlock()->getParent()->getName().str()
    : Str("closure");
  auto index = 0uz;
  while (emission_module->getFunction(codegen::mangle::MangleClosureName(enclosing, index)) != nullptr) { ++index; }
  const auto llvm_fn = llvm::Function::Create(
    llvm_fn_ty, llvm::Function::InternalLinkage,
    codegen::mangle::MangleClosureName(enclosing, index), emission_module);

  // What its definition promises, as a function's does ("ApplyFnAttrs"): it never unwinds; its env at 0, when it has
  // captures, is its own, laid out as "closure_env_ty" (null when there are none); its borrow parameters as a
  // function's ("BorrowParamAttrs").
  llvm_fn->addFnAttr(llvm::Attribute::NoUnwind);
  auto param_attrs = Vec<codegen::FnParamAttrs>{
    PcGroup->CaptureGroup->Captures.empty()
      ? codegen::FnParamAttrs()
      : codegen::FnParamAttrs{.IsBorrow = true, .Pointee = closure_env_ty}};
  for (auto const *const param : PcGroup->ParamGroup->GetAllParams()) {
    auto const *const conv = param->Type.Get()->GetConvention();
    if (conv == nullptr) {
      param_attrs.emplace_back();
      continue;
    }
    param_attrs.push_back(codegen::BorrowParamAttrs(
      TypeRef::Of(*param->Type.Get()->WithoutConvention(), *sm.CurrentScope), *conv == ConventionTag::MUT, false,
      *sm.CurrentScope, ctx));
  }
  codegen::ApplyFnAttrs(*llvm_fn, param_attrs, 0);

  // What a call through the closure's value will check its
  // function against: its own function type's signature.
  const auto fn_sup = marker_sups::FindFnSup(*InferType(sm, meta), *sm.CurrentScope);
  codegen::StampCfiFn(*llvm_fn, fn_sup);

  // What a call through a value of this closure's own type reaches: this function ("DirectClosureCalls").
  codegen::StampClosureFn(*llvm_fn, InferTypeRef(sm, meta));

  {
    // The body is generated as its own function: the enclosing one's context is
    // put back after. Its debug info is a subprogram at the closure.
    const auto guard = llvm::IRBuilderBase::InsertPointGuard(ctx.Builder);
    const auto _fn_guard = MetaGuard(meta, true);
    codegen::BeginFnBody(ctx, *llvm_fn, PosStart());
    meta.EnterFn(FromPtr(Tok.get()), ret_type, ret_type, *sm.CurrentScope);
    // Not the enclosing coroutine's: a "ret" here returns from the closure,
    // rather than joining that coroutine's final block.
    meta.LlvmGenerator = nullptr;
    const auto closure_temporaries = codegen::TemporaryDepth(ctx);
    meta.TemporaryBase = closure_temporaries;

    {
      const auto _meta_guard = MetaGuard(meta);

      // Copy the memory check's meta reset changes to prevent leakage between
      // info from outside the closure and inside the closure.
      meta.ClearAssignmentTarget();
      meta.LlvmAssignmentTarget = nullptr;

      const auto _outer_guard = sm.Enter(*PcGroup);
      const auto outer_scope = sm.CurrentScope;
      PcGroup->CodeGenInClosure(closure_env_ty, sm, meta, ctx);
      const auto _inner_guard = sm.Enter(*this);
      auto body_val = Body->CodeGen(sm, meta, ctx);

      // Terminate the closure function with a return of the body's
      // value (closures return their body implicitly), as a "ret"
      // returns one: the value is made first, while everything it
      // reads is alive. A borrow returned as the value it points
      // at - a copyable capture like "|caps &a| -> S32 { a }", or
      // "|v: Vec[S32]| -> S32 { v[0_uz] }" - is read through, the
      // way a borrowed argument is for a by-value parameter (a
      // closure never returns a borrow: second class). Then what
      // the body still holds is dropped: an expression body's
      // temporaries (a block drops its own), then the parameters
      // and captures still owned.
      if (not ctx.Builder.GetInsertBlock()->hasTerminator()) {
        const auto body_ref = Body->InferTypeRef(sm, meta);
        if (body_val != nullptr and body_ref.IsBorrowed() and not llvm_ret_ty->isVoidTy()) {
          body_val = ctx.Builder.CreateLoad(llvm_ret_ty, body_val, "closure.ret.copy");
        }

        // Coerced as a "ret" coerces: a member into a variant return
        // type, and a named function into a function type.
        if (body_val != nullptr and not llvm_ret_ty->isVoidTy()) {
          const auto ret_ref = TypeRef::Of(*ret_type, *sm.CurrentScope);
          body_val = codegen::CoerceToSlot(body_val, ret_ref, body_ref, sm, "closure.ret.variant", ctx);
        }
        codegen::EmitTemporaryDrops(closure_temporaries, sm, meta, ctx);
        codegen::EmitOwnedDrops(*outer_scope, meta.Facts->Ends.Of(*this), *this, sm, meta, ctx);
        codegen::EmitFnReturn(body_val, ctx);
      }

      // The closure's temporaries belong to its own function: none is
      // left for the statement the closure is written in.
      codegen::PopTemporaries(closure_temporaries, ctx);
    }
  }

  // An environment holding a capture by value may outlive this frame (the closure is moved out of it), so it goes on
  // the heap. One holding only borrows, "&" or "&mut", stays on the stack: a closure holding a borrow cannot outlive
  // its frame - returning it, or an object or future holding it, is E85; a dropped "Fut" waits for its task; a thread
  // refuses it (not "ThreadSafe") - and two live closures holding "&mut" of one place, which would share a loop's
  // slot, are two "&mut" loans. Its header says it is not owned, so nothing frees it. A closure capturing nothing has
  // no environment.
  const auto on_heap = _StrongestCapture() == ConvRank(Nullopt);
  const auto drop_captures = _BuildDropCaptures(*llvm_fn, closure_env_ty, sm, meta, ctx);
  const auto env = PcGroup->CaptureGroup->Captures.empty()
    ? static_cast<llvm::Value*>(llvm::ConstantPointerNull::get(ctx.Builder.getPtrTy()))
    : codegen::EmitNewClosureEnv(closure_env_ty, on_heap, drop_captures, "closure.env", ctx);

  for (auto const &[i, capture] : PcGroup->CaptureGroup->Captures | genex::views::enumerate) {
    const auto field_ptr = ctx.Builder.CreateStructGEP(
      closure_env_ty, env, codegen::ClosureEnvCaptureIndex(i), "closure.env.gep." + std::to_string(i));

    // For a borrowed capture (&x / &mut x) the env field is a
    // pointer to what is captured; for a by-value (mov) capture,
    // it is the value itself. A variable that is already a borrow
    // (an "out: &mut Str" parameter) is re-borrowed, so the field
    // is the address it points at, not that of the local holding
    // the pointer - writing through the latter overwrote the local.
    const auto val = capture->Conv != nullptr
      ? codegen::LlvmAddrOf(*capture->Val, sm, meta, ctx)
      : capture->Val->CodeGen(sm, meta, ctx);
    ctx.Builder.CreateStore(val, field_ptr);
  }

  // Build the closure value as its FunXXX type, which lowers to a
  // { fn_ptr, env_ptr } pair (RegisterLlvmTypeInfo).
  const auto llvm_closure_ty = llvm::cast<llvm::StructType>(
    codegen::GetLlvmTypeOf(InferTypeRef(sm, meta), ctx));

  return codegen::BuildAggregate(
    llvm_closure_ty, {{0, llvm_fn}, {1, env}}, "closure.obj", ctx);
}

auto spp::asts::ClosureExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // A closure is its own special type, which superimposes the
  // functional one. Before analysis has minted it there is nothing
  // to give but the functional type itself, which is what every
  // reader saw before closures had a type of their own.
  const auto resolved = meta.Facts->Closures.Find(*this);
  return resolved.has_value() and resolved->Type != nullptr ? resolved->Type : _FnType(sm, meta);
}

auto spp::asts::ClosureExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // The closure's type is built as syntax (its mock, or the
  // functional type); resolved where it is read.
  const auto type = InferType(sm, meta);
  return type != nullptr ? TypeRef::Of(*type, *sm.CurrentScope) : TypeRef();
}

auto spp::asts::ClosureExpressionAst::_StrongestCapture() const -> std::uint8_t {
  // The strongest convention a capture takes its variable by ("ConvRank"); "&" (0) when there are none.
  auto rank = std::uint8_t{0};
  for (auto const &cap : PcGroup->CaptureGroup->Captures) { rank = std::max(rank, ConvRank(FromPtr(cap->Conv.get()))); }
  return rank;
}

auto spp::asts::ClosureExpressionAst::_FnType(
  ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst> {
  auto param_types = PcGroup->ParamGroup->Params
    | genex::views::transform([](auto const &x) { return x->Type.Get(); })
    | genex::to<Vec>();

  // The most constraining capture decides the kind ("_StrongestCapture"). A copied capture still makes a FunMov: its
  // env is on the heap, and a FunRef is Copy and never dropped, so the env would leak; the consuming call frees it.
  const auto resolved = meta.Facts->Closures.Find(*this);
  const auto ty = generate::common_types::FunTypeFor(
    PosStart(), _StrongestCapture(), generate::common_types::TupleType(PosStart(), std::move(param_types)),
    resolved.has_value() ? resolved->RetType : nullptr);

  // Analyse the type and return it.
  ty->Analyse(sm, meta);
  return ty;
}

auto spp::asts::ClosureExpressionAst::_MakeMockType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  IMPORT_UTILS_AND_UID;
  using analyse::scopes::BumpTypeStructureGeneration;
  using analyse::scopes::Scope;
  using analyse::scopes::ScopeBlockName;
  using analyse::scopes::TypeSymbol;

  // The functional type is what the mock superimposes, so it
  // has to resolve before there is anything to attach to.
  const auto fun_type = _FnType(sm, meta);
  const auto fun_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(fun_type.get()));
  if (fun_sym == nullptr or fun_sym->LinkedScope == nullptr) {
    Ice(*this, *sm.CurrentScope, "closure's function type has nullptr type symbol or scope");
  }

  // Registered globally rather than against the frame or the
  // module the closure was written in. A closure handed to a
  // generic is resolved again inside that generic's own scope.
  const auto mod_scope = sm.GlobalScope();
  auto mock_name = MakeShared<TypeIdentifierAst>(
    PosStart(), Str("$closure") + Uid(), nullptr);
  auto mock_ast = MakeUnique<ClassPrototypeAst>(
    SPP_NO_ANNOTATIONS, nullptr, mock_name, nullptr, nullptr);
  auto mock_scope = MakeUnique<Scope>(
    ScopeBlockName::FromParts("closure-type", {mock_name.get()}, PosStart()),
    *mod_scope, *mock_ast);

  // Build the symbol for this mock type name, for storage in
  // the symbol table.
  const auto mock_sym = MakeShared<TypeSymbol>(
    mock_name, mock_ast.get(), mock_scope.get(),
    mod_scope, TypeKind::ClosureMock, utils::Visibility::kPublic);

  // Hook the genuine function type into the closure mock type's
  // sup scope list, as happens with normal overload resolution
  // of functions / methods.
  // Attached here, so nothing attaches it again on read (which would start the list afresh).
  mock_scope->EditSups([&](Vec<Scope*> &sups) { sups.emplace_back(fun_sym->LinkedScope); });
  mock_scope->Sups = Scope::SupsState::kSettled;
  mock_scope->LinkedTypeSymbol = mock_sym;

  // Use the captures to determine if the closure can be copied
  // which is based on the state of the captures values; if they
  // are all copyable, so is the closure.
  mock_sym->Markers.Copyable = genex::all_of(
    PcGroup->CaptureGroup->Captures,
    [](auto const &cap) { return cap->Conv != nullptr and *cap->Conv == ConventionTag::REF; });

  // As the $closure types are unique per closure, we can directly
  // attach the ThreadSafe constraint to the mock type. This is
  // required for the thread `spawn` function.
  mock_sym->Markers.ThreadHazard = genex::any_of(
    PcGroup->CaptureGroup->Captures, [&](auto const &cap) {
      if (cap->Conv != nullptr) { return true; }
      const auto cap_sym = sm.CurrentScope->FindVarSymbol(FromPtr(cap->Val->template To<IdentifierAst>()));
      const auto cap_type_sym = cap_sym->TypeRefIn(*sm.CurrentScope).Symbol;
      return cap_type_sym != nullptr and not cap_type_sym->IsThreadSafe();
    });

  // Add the $closure type symbol into the module scope and save
  // then scope into the temp scopes for persistence.
  mod_scope->AddTypeSymbol(mock_sym);
  MockFnTypes().insert_or_assign(mock_name->Name, fun_type);
  sm.Tree().TempAsts.emplace_back(std::move(mock_ast));
  sm.Tree().TempScopes.emplace_back(
    std::move(mock_scope));
  return mock_name;
}

auto spp::asts::ClosureExpressionAst::MockFnType(
  const StrView mock_name) -> TypeAst const* {
  const auto it = MockFnTypes().find(Str(mock_name));
  return it != MockFnTypes().end() ? it->second.get() : nullptr;
}

SPP_MOD_END
