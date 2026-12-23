module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.postfix_expression_operator_function_call_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.monomorphization;
import spp.analyse.utils.overload_resolution;
import spp.analyse.utils.packs;
import spp.analyse.utils.regions;
import spp.analyse.utils.self_type;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.convention_ast;
import spp.asts.convention_mut_ast;
import spp.asts.coroutine_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.float_literal_ast;
import spp.asts.fold_expression_ast;
import spp.asts.function_call_argument_ast;
import spp.asts.function_call_argument_group_ast;
import spp.asts.function_call_argument_keyword_ast;
import spp.asts.function_call_argument_positional_ast;
import spp.asts.function_implementation_ast;
import spp.asts.function_implementation_lowered_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_required_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_group_ast;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.integer_literal_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.literal_ast;
import spp.asts.local_variable_single_identifier_alias_ast;
import spp.asts.local_variable_single_identifier_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_keyword_res_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.postfix_expression_operator_static_member_access_ast;
import spp.asts.statement_ast;
import spp.asts.subroutine_prototype_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.sup_prototype_functions_ast;
import spp.asts.token_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.builtins;
import spp.codegen.llvm_abi;
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_dyn;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.lsp.resolution_index;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.uid;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeKind);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The convention a parameter is declared with: a "self"
  /// parameter keeps it in "Conv", rather than in its type.
  static auto ParamConvention(spp::asts::FunctionParameterAst const &param) -> spp::asts::ConventionAst const*;
}

auto spp::asts::ParamConvention(spp::asts::FunctionParameterAst const &param) -> spp::asts::ConventionAst const* {
  if (const auto self = param.To<spp::asts::FunctionParameterSelfAst>(); self != nullptr) { return self->Conv.get(); }
  return param.Type->GetConvention();
}

SPP_MOD_BEGIN
spp::asts::PostfixExpressionOperatorFunctionCallAst::PostfixExpressionOperatorFunctionCallAst(
  decltype(GnArgGroup) &&generic_arg_group,
  decltype(FnArgGroup) &&arg_group,
  decltype(Fold) &&fold) :
  GnArgGroup(std::move(generic_arg_group)),
  FnArgGroup(std::move(arg_group)),
  Fold(std::move(fold)),
  _OverloadInfo(Nullopt),
  _Indirect(Nullopt),
  _IsAsync(nullptr),
  _IsCoroAndAutoResume(false) {
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->GnArgGroup);
  SPP_SET_AST_TO_DEFAULT_IF_NULLPTR(this->FnArgGroup);
  Source.OriginalExpr = this;
}

spp::asts::PostfixExpressionOperatorFunctionCallAst::~PostfixExpressionOperatorFunctionCallAst() = default;

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::PosStart() const -> std::size_t {
  // Use the generic argument group.
  return not GnArgGroup->Args.empty() ? GnArgGroup->PosStart() : FnArgGroup->PosStart();
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::PosEnd() const -> std::size_t {
  // Use the fold or function argument group.
  return Fold ? Fold->PosEnd() : FnArgGroup->PosEnd();
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    AstClone(GnArgGroup),
    AstClone(FnArgGroup),
    AstClone(Fold));
  if (Source.OriginalExpr != this) {
    ast->Source.OriginalExpr = Source.OriginalExpr;
  }
  ast->_OverloadInfo = _OverloadInfo;
  ast->_Indirect = _Indirect;
  ast->_IsAsync = _IsAsync;
  ast->IsForwarding = IsForwarding;
  ast->_FoldedAsts = AstCloneVec(_FoldedAsts);
  ast->_FoldCallee = _FoldCallee;
  ast->_FoldArgsScope = _FoldArgsScope;
  ast->_FoldTemps = AstCloneVec(_FoldTemps);
  ast->_FoldUnconsumed = _FoldUnconsumed;
  ast->_Drops = _Drops;
  ast->_OpenFolded = AstCloneVec(_OpenFolded);
  ast->_OpenFoldType = _OpenFoldType;
  ast->_FoldIsVoid = _FoldIsVoid;
  ast->_IsCoroAndAutoResume = _IsCoroAndAutoResume;
  ast->_OnceLet = AstClone(_OnceLet);
  ast->_OnceRes = AstClone(_OnceRes);
  ast->_OnceYieldsBorrow = _OnceYieldsBorrow;
  ast->_IsFrameCall = _IsFrameCall;
  ast->_OpenSpreadAsts = AstCloneVec(_OpenSpreadAsts);
  ast->_OpenSpreadType = _OpenSpreadType;
  ast->_IsOpenSpreadRemainder = _IsOpenSpreadRemainder;
  ast->_DynSlot = _DynSlot;
  return ast;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(GnArgGroup);
  SPP_STRING_APPEND(FnArgGroup);
  SPP_STRING_APPEND(Fold);
  SPP_STRING_END;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_AnalyseFold(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Every call calls the one callee, so a method's receiver is evaluated once ("expr_utils::HoistOnce"), as a binary
  // fold's operand is: "make().m(xs).." calls "m" on one "make()", not one per element.
  _FoldCallee = AstCloneShared(Lhs);
  auto receiver = Shared<IdentifierAst>(nullptr);
  auto const *const access = Lhs->To<PostfixExpressionAst>();
  auto const *const member = access != nullptr ? access->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>() : nullptr;
  if (member != nullptr) {
    if (auto hoisted = expr_utils::HoistOnce(*access->Lhs, "$fold", sm, meta); hoisted.Let != nullptr) {
      _FoldTemps.emplace_back(std::move(hoisted.Let));
      receiver = hoisted.Name;
      auto callee = MakeUnique<PostfixExpressionAst>(
        AstClone(hoisted.Name), MakeUnique<PostfixExpressionOperatorRuntimeMemberAccessAst>(nullptr, AstClone(member->Name)));
      callee->Stage7_AnalyseSemantics(sm, meta);
      _FoldCallee = std::move(callee);
    }
  }

  // Each element is a whole call over that callee.
  _FoldUnconsumed.clear();
  auto open = false;
  _FoldedAsts = _HandleFnFolding(sm, meta, _FoldUnconsumed, open);
  for (auto const &ast : _FoldedAsts) { ast->Stage7_AnalyseSemantics(sm, meta); }

  // The calls consume a hoisted receiver only if the method takes "self" by value, and only if there is a call.
  if (receiver != nullptr) {
    auto const *const first = _FoldedAsts.empty() ? nullptr : _FoldedAsts.front()->Op->To<PostfixExpressionOperatorFunctionCallAst>();
    auto const *const self_param = first != nullptr and first->_OverloadInfo.has_value()
      ? first->_OverloadInfo->Proto->FnParamGroup->GetSelfParam()
      : nullptr;
    if (self_param == nullptr or self_param->Conv != nullptr) { _FoldUnconsumed.emplace_back(receiver); }
  }

  // A callee returning "Void" makes the fold "Void": it is run for its effects, and every element calls the one
  // callee, so all return alike. Otherwise, over an open pack or tuple, the one call checked stands for as many as it
  // has elements: the fold is the open tuple of what each returns. A fold of no calls (over "()") is "()".
  _OpenFoldType = nullptr;
  _FoldIsVoid = not _FoldedAsts.empty() and type_predicates::IsTypeVoid(
    _FoldedAsts.front()->InferTypeRef(sm, meta), *sm.CurrentScope);
  if (not _FoldIsVoid and open) {
    const auto each = _FoldedAsts.front()->InferType(sm, meta);
    const auto hidden = analyse::utils::packs::DeclareHiddenPack(
      "FoldOf" + spp::utils::Uid(), *each, this, Fold->PosStart(), *sm.CurrentScope);
    _OpenFoldType = generate::common_types::TupleType(Fold->PosStart(), {hidden});
    _OpenFoldType->Stage7_AnalyseSemantics(sm, meta);
  }
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_ResolveIndirect(
  TypeAst const &indirect, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using generate::common_types_precompiled::FUN_REF;
  using generate::common_types_precompiled::FUN_MUT;

  // A "FunRef" is borrowed, a "FunMut" borrowed mutably, and a
  // "FunMov" taken.
  const auto head = TypeRef::ForKindCheck(indirect, *sm.CurrentScope);
  const auto is_fun = [&](auto const &tmpl) {
    return head.KindSymbol() != nullptr and head.IsA(*tmpl, *sm.CurrentScope);
  };
  const auto conv = is_fun(FUN_MUT) ? ConventionTag::MUT : is_fun(FUN_REF) ? ConventionTag::REF : ConventionTag::MOV;
  auto &lhs = *Lhs;
  const auto callee = lhs.InferTypeRef(sm, meta);
  _Indirect = _IndirectInfo{
    .Conv = conv, .Callee = MakeShared<TypeRef>(callee.WithoutConvention()),
    .FnSup = MakeShared<TypeRef>(marker_sups::FindFnSup(
      *lhs.InferType(sm, meta)->WithConvention(nullptr), *sm.CurrentScope)),
    .Borrowed = callee.IsBorrowed()};

  // A "FunMov" (that is not a "FunMut") is called by value, so
  // calling one held through a borrow ("v[i]", a "&FunMov"
  // parameter) moves it out of the borrow - the rule a method
  // taking "self" by value has (see "FunctionCallArgumentGroupAst"
  // ::Stage8_CheckMemory). The function type has its borrow
  // stripped, so the expression's own type is read.
  if (conv != ConventionTag::MUT and callee.IsBorrowed() and callee.WithoutConvention().IsMoveOnly()) {
    common_errors::RaiseMovedOutOfBorrow(lhs, FromPtr(sm.CurrentScope->FindVarSymbolOutermost(lhs).first));
  }
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // A call is resolved once: a clone of a resolved call carries its
  // resolution, and analysing it again would only repeat it. A fold
  // never sets "_OverloadInfo", so it is analysed afresh (which is why
  // it resets its own state below).
  if (_OverloadInfo.has_value() or _OpenSpreadType != nullptr) {
    if (_IsCoroAndAutoResume and meta.ParameterDefaultScope == nullptr) { _MakeOnceFrame(sm, meta); }
    return;
  }

  // Analyse the generic arguments, find what is called and its
  // candidates once, and analyse the function call arguments
  // against them before determining the overload.
  auto solver = Opt<overload_resolution::OverloadSolver>();
  {
    const auto _meta_guard = MetaGuard(meta);
    meta.ReturnTypeOverloadResolverType = nullptr;

    // A static receiver left for this call ("Vec" in "Vec::from(&[1, 2])") has no candidates to analyse the arguments
    // against until the arguments infer it ("_InferStaticReceiver", below), so they are analysed against none.
    auto *const deferred = _DeferredStaticAccess();
    if (deferred == nullptr) {
      solver.emplace(*this, *Lhs, sm, meta);
      const auto expected_comp = solver->ExpectedCompArgTypes();
      for (auto i = 0uz; i < GnArgGroup->Args.size(); ++i) { GnArgGroup->Args[i]->ExpectedCompType = expected_comp[i]; }
    }
    GnArgGroup->Stage7_AnalyseSemantics(sm, meta);

    // A borrow cannot be a generic argument: binding "T" to "&Str"
    // makes every "T" in the function one, so a "T" the body stores
    // would store it. Never exempt, as a function is not a generator
    // or a function type (see "TypeIdentifierAst::Stage7").
    for (auto const *const arg : GnArgGroup->GetTypeArgs()) {
      common_errors::RequireNotBorrowed(*arg->TypeVal, *arg->TypeVal, "generic argument", sm, false);
    }
    if (solver.has_value()) { FnArgGroup->ExpectedTypes = solver->ExpectedArgTypes(); }

    // A fold's arguments are analysed in a scope of their own (see
    // "_FoldArgsScope").
    _FoldArgsScope = nullptr;
    _FoldTemps.clear();
    if (Fold != nullptr) {
      auto scope_name = analyse::scopes::ScopeBlockName::FromParts("fold-args", {}, FnArgGroup->PosStart());
      sm.CreateAndMoveIntoNewScope(std::move(scope_name), *this);
      _FoldArgsScope = sm.CurrentScope;
    }
    {
      // A fold's arguments may name a pack whole ("j(xs).."), each argument passing that on to its name alone.
      const auto _pack_guard = spp::utils::functions::ScopedAssign(meta.AllowPackWhole, Fold != nullptr);
      FnArgGroup->Stage7_AnalyseSemantics(sm, meta);
    }
    if (Fold != nullptr) { sm.MoveOutOfCurrentScope(); }

    // The receiver written from the arguments, and the call's candidates found on it, as if it had been written.
    if (deferred != nullptr) {
      _InferStaticReceiver(*deferred, sm, meta);
      solver.emplace(*this, *Lhs, sm, meta);
    }
  }

  // If we are function folding, create transformed asts.
  if (Fold != nullptr) {
    _AnalyseFold(sm, meta);
    return;
  }

  // A spread the argument group left in place is of an open tuple
  // (a template's variadic parameter), whose length decides the
  // overload: resolved per length instead. The remainder call
  // "_ResolveOpenSpread" builds resolves its spread as written.
  if (not _IsOpenSpreadRemainder) {
    for (auto i = 0uz; i < FnArgGroup->Args.size(); ++i) {
      if (not FnArgGroup->Args[i]->IsSpread()) { continue; }
      _ResolveOpenSpread(i, solver->MaxParams(), sm, meta);
      return;
    }
  }

  // Resolve the overload for this function call.
  auto [overload, indirect] = solver->Resolve();

  // An indirect callee is called through its function type, which
  // decides how the call holds it.
  if (indirect != nullptr) { _ResolveIndirect(*indirect, sm, meta); }

  // Set the overload to the only pass overload.
  _OverloadInfo = _OInfo{
    .OverloadScope = overload.FnScope,
    .Proto = overload.Proto,
    .SelfId = overload.SelfId,
    .HasReceiver = overload.HasReceiver
  };

  // Use the hook to record information for the resolution and
  // completion plugin.
  if (overload.FnScope != nullptr) {
    lsp::resolution_index::RecordFnCallArguments(
      *FnArgGroup, sm, meta, *overload.Proto, *overload.FnScope);
  }

  // Only now are the arguments rewritten into what the chosen overload takes.
  overload_resolution::ElaborateCall(*FnArgGroup, overload, sm, meta);

  // An argument naming a function, passed as a function type, is
  // the overload that type picks; a generic one is minted here.
  auto const &params = _OverloadInfo->Proto->FnParamGroup->Params;
  for (auto i = 0uz; i < FnArgGroup->Args.size() and i < params.size(); ++i) {
    fn_values::InstantiateFnValue(
      FnArgGroup->Args[i]->InferTypeRef(sm, meta),
      TypeRef::Of(*params[i]->Type, *sm.CurrentScope), sm, meta);
  }
  _RequireValueTypes(sm, meta);

  // A call through a "dyn" type resolves (above, against the type it is written over) to a method a vtable slot holds,
  // or it cannot be made at all. Code generation calls through that slot of the receiver's vtable.
  if (const auto dyn_receiver = _DynReceiver(sm, meta); dyn_receiver.Symbol != nullptr) {
    const auto dyn_type = dyn_receiver.AstIn(*sm.CurrentScope)->ToString();
    if (const auto why = dyn_dispatch::WhyNotDispatchable(*_OverloadInfo->Proto); why.has_value()) {
      Raise<SppDynCallNotDispatchableError>(ERR_ARGS(*this, *why->first, why->second, dyn_type));
    }
    const auto w = type_members::DynTargetOf(dyn_receiver, *sm.CurrentScope);
    _DynSlot = dyn_dispatch::SlotIndexOf(*w.Symbol, *_OverloadInfo->Proto);
    if (not _DynSlot.has_value()) { Ice(*this, *sm.CurrentScope, "a dispatchable method has no vtable slot"); }
  }

  // An abstract method has no body to run. Through a receiver it is the
  // override the receiver's class gives (an inherited default is resolved
  // again per class), through "dyn" a vtable slot, and through "Self" or a
  // generic parameter whatever each instance names. Named on a concrete type
  // ("A::f(&b)"), it is the abstract method itself.
  if (_OverloadInfo->Proto->AbstractAnnotation != nullptr and not _DynSlot.has_value()) {
    auto const *const callee = Lhs != nullptr ? Lhs->To<PostfixExpressionAst>() : nullptr;
    auto const *const access = callee != nullptr
      ? callee->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>()
      : nullptr;
    auto const *const named = access != nullptr and not access->IsWrittenOnSelf()
      ? callee->Lhs->To<TypeAst>()
      : nullptr;
    auto const *const named_sym = named != nullptr
      ? sm.CurrentScope->FindTypeSymbol(FromPtr(named))
      : nullptr;
    RaiseIf<SppFunctionCallAbstractFunctionError>(
      named_sym != nullptr and not named_sym->IsGn(),
      ERR_ARGS(*_OverloadInfo->Proto, *this));
  }

  // A unit test belongs to the harness, not to the program.
  // Calling one would run it as part of whatever called it,
  // and there is no sensible meaning for that, so the call
  // is rejected wherever it appears.
  if (const auto test_annotation = _OverloadInfo->Proto->TestAnnotation;
    test_annotation != nullptr and not meta.IsTestHarness) {
    Raise<SppUnitTestNotCallableError>(ERR_ARGS(*this, *test_annotation));
  }

  // Check that if we are in a cmp context, that the overload
  // is also cmp.
  RaiseIf<SppInvalidCompTimeOperationError>(
    meta.EnclosingFnCmp != nullptr and _OverloadInfo->Proto->TokCmp == nullptr,
    ERR_ARGS(*this));

  // Special case for GenOnce called as a coroutine => auto
  // move into the "Yield" type.
  if (_OverloadInfo->Proto->TokFun->TokenType == lex::SppTokenType::KW_COR) {
    // This needs to be any type that EXTENDS GenOnce, not
    // just GenOnce itself.
    auto const &proto_ret_type = _OverloadInfo->Proto->ReturnType;
    const auto gen = marker_sups::FindGenSup(
      TypeRef::Of(*proto_ret_type, *sm.CurrentScope), *sm.CurrentScope,
      *Lhs, [&] { return proto_ret_type; }, "GenOnce collapse");
    _IsCoroAndAutoResume = not _IsFrameCall and marker_sups::IsGenOnce(gen, *sm.CurrentScope);
    _OnceYieldsBorrow = _IsCoroAndAutoResume and marker_sups::GenYieldOf(gen).IsBorrowed();
  }
  // A default makes its frames in the call taking it ("CompilerMetaData::ParameterDefaultScope").
  if (_IsCoroAndAutoResume and meta.ParameterDefaultScope == nullptr) { _MakeOnceFrame(sm, meta); }
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_MakeOnceFrame(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // A clone analysed where its frame is declared already has it; one analysed elsewhere makes its own.
  IMPORT_UTILS_AND_UID;
  if (_OnceLet != nullptr) {
    auto const *const name = _OnceRes->Lhs->To<IdentifierAst>();
    if (sm.CurrentScope->FindVarSymbol(FromPtr(name)) != nullptr) { return; }
  }

  // The frame is declared where a temporary of this statement is ("Scope::TemporaryHome"). One yielding a borrow given
  // to a binding is declared with that binding ("CompilerMetaData::FrameHome"): the borrow may point into the frame.
  auto frame_call = AstClone(this);
  frame_call->_IsCoroAndAutoResume = false;
  frame_call->_IsFrameCall = true;
  frame_call->_OnceLet = nullptr;
  frame_call->_OnceRes = nullptr;
  frame_call->_Inferred = nullptr;
  auto name = MakeShared<IdentifierAst>(PosStart(), "$once." + spp::utils::Uid());
  name->TakeSpanOf(*this);
  // Over the analysed callee: analysing a clone of it again would open its
  // scopes twice ("(case c { a } else { b }).m()").
  _OnceLet = MakeLet(name, PostfixExpressionAst::NewOverAnalysedLhs(AstClone(Lhs), std::move(frame_call)), true);
  _OnceLet->Var->As<LocalVariableSingleIdentifierAst>()->DeclareIn = _OnceYieldsBorrow and meta.FrameHome != nullptr
    ? meta.FrameHome
    : sm.CurrentScope->TemporaryHome();
  _OnceRes = MakeUnique<PostfixExpressionAst>(
    AstClone(name), MakeUnique<PostfixExpressionOperatorKeywordResAst>(nullptr, nullptr, nullptr));
  const auto _meta_guard = MetaGuard(meta);
  meta.ClearAssignmentTarget();
  _OnceLet->Stage7_AnalyseSemantics(sm, meta);
  _OnceRes->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_DynReceiver(
  ScopeManager &sm, CompilerMetaData &meta) const -> TypeRef {
  IMPORT_UTILS;
  // A method called on a value ("w.m()") whose type is a "dyn" type, borrowed or not; or reached by forwarding to one
  // ("s.m()" with "s: Single[dyn W]"), where the receiver is the forwarding call ("s.fwd_ref()").
  auto const *const postfix = Lhs->To<PostfixExpressionAst>();
  auto const *const member = postfix != nullptr ? postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>() : nullptr;
  if (member == nullptr) { return TypeRef(); }
  auto *const fwd_receiver = member->GetFwdReceiver();
  auto &receiver_expr = fwd_receiver != nullptr ? static_cast<ExpressionAst&>(*fwd_receiver) : *postfix->Lhs;
  const auto receiver = receiver_expr.InferTypeRef(sm, meta).WithoutConvention();
  return type_predicates::IsTypeDyn(receiver, *sm.CurrentScope) ? receiver : TypeRef();
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_RequireValueTypes(
  ScopeManager const &sm, CompilerMetaData const &meta) const -> void {
  IMPORT_UTILS;
  // The chosen overload's types, read in its own scope, where a "T" its instance binds is what it is bound to. Its
  // return is a value made here: never of an abstract type ("make[A]()"). A "dyn" type has no size, so it cannot
  // take one by value, return one, or measure one either. Only the call is refused: an instance substituting
  // "T = dyn W" or "T = A" into a by-value "T" exists, uncallable.
  auto const &proto = *_OverloadInfo->Proto;
  auto const &scope = _OverloadInfo->OverloadScope != nullptr ? *_OverloadInfo->OverloadScope : *sm.CurrentScope;
  if (meta.CurrentStage >= spp::asts::meta::CompilerStage::kPreAnalyseSemantics) {
    common_errors::RequireNotAbstractByValue(*proto.ReturnType, *this, scope, true);
  }
  auto const &params = proto.FnParamGroup->Params;
  for (auto i = 0uz; i < params.size(); ++i) {
    auto const &at = i < FnArgGroup->Args.size() ? static_cast<Ast const&>(*FnArgGroup->Args[i]) : *this;
    common_errors::RequireNoDynByValue(*params[i]->Type, at, "argument", scope, true);
  }
  common_errors::RequireNoDynByValue(*proto.ReturnType, *this, "return value", scope, true);

  // "size_of[T]"/"align_of[T]" of a "dyn" type, or of anything holding one by value, has no answer.
  const auto intrinsic = proto.GetIntrinsicName();
  if (intrinsic == "std.mem.ops.size_of" or intrinsic == "std.mem.ops.align_of") {
    const auto t_ast = TypeIdentifierAst::FromString("T");
    common_errors::RequireNoDynByValue(*t_ast, *this, intrinsic->substr(intrinsic->rfind('.') + 1), scope, true);
  }
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // A "GenOnce" is its frame's "let", then its "res": what it yields is held as a resumed generator's is. A default,
  // analysed where it is written with no frame, makes it in the call taking it.
  if (_IsCoroAndAutoResume and _OnceLet == nullptr and meta.ParameterDefaultScope == nullptr) {
    const auto _meta_guard = MetaGuard(meta);
    meta.CurrentStage = meta::CompilerStage::kAnalyseSemantics;
    _MakeOnceFrame(sm, meta);
  }
  if (_OnceLet != nullptr) {
    {
      const auto _meta_guard = MetaGuard(meta);
      meta.ClearAssignmentTarget();
      _OnceLet->Stage8_CheckMemory(sm, meta);
    }
    _OnceRes->Stage8_CheckMemory(sm, meta);
    return;
  }

  // If a fold is taking place, analyse the folded
  // transformations.
  if (Fold != nullptr) {
    _SkipFoldArgsScope(sm);
    for (auto const &temp : _FoldTemps) { temp->Stage8_CheckMemory(sm, meta); }

    // A fold over a template's open pack or tuple uses the whole of it, not just the element it is checked on: it
    // must hold every element first, and has moved them all after, unless each is copied or the fold borrows them.
    for (auto const &name : _OpenFolded) {
      mem_utils::ValidateSymbolMemory(*name, *this, sm, meta, {.MarkMoves = false});
    }
    for (auto const &ast : _FoldedAsts) { ast->Stage8_CheckMemory(sm, meta); }
    // A temporary no call took (a receiver or argument only borrowed, or any, when no call reads it) is dropped
    // after the calls: what it still holds, then it is gone.
    auto fold_drops = Vec<drop_utils::OwnedValue>();
    for (auto const &name : _FoldUnconsumed) {
      auto *const sym = sm.CurrentScope->FindVarSymbol(FromPtr(name.get()));
      if (sym == nullptr) { continue; }
      auto &state = memory_state::StateOf(*sm.CurrentScope, *sym);
      if (auto value = drop_utils::OwnedOnPath(*sym, state, *sm.CurrentScope, *this, sm, meta)) {
        fold_drops.emplace_back(std::move(*value));
        state.MovedBy(*this);
      }
    }
    _Drops.Fold = std::move(fold_drops);
    for (auto const &name : _OpenFolded) {
      auto *const sym = sm.CurrentScope->FindVarSymbol(FromPtr(name.get()));
      const auto borrows = genex::any_of(FnArgGroup->GetAllArgs(), [&](auto const *const arg) {
        auto const *const id = arg->Val->template To<IdentifierAst>();
        return id != nullptr and *id == *name and arg->Conv != nullptr;
      });
      // A borrowed tuple's elements are read through the borrow, as a pack of borrows' are.
      const auto whole = sym->TypeRefIn(*sm.CurrentScope);
      const auto element = sym->Pack.has_value()
        ? TypeRef::Of(*sym->Pack->Element, *sm.CurrentScope)
        : type_compare::OpenTupleElement(whole.WithoutConvention(), 0, *sm.CurrentScope);
      if (not borrows and not whole.IsBorrowed() and not element.IsBorrowed() and (element.Symbol == nullptr or not element.Symbol->IsCopyable())) {
        memory_state::StateOf(*sm.CurrentScope, *sym).MovedBy(*this);
      }
    }
    return;
  }

  // An indirect callee is used by the call: taken by a "FunMov" call, borrowed by the others.
  if (_Indirect.has_value() and _Indirect->Conv == ConventionTag::MOV) {
    // Calling a "FunMov" consumes it where it stands, so what it
    // borrows is used up with it rather than carried anywhere -
    // unlike moving the closure away, which the rule against
    // moving a holder of escaping borrows is there for.
    mem_utils::ValidateSymbolMemory(
      *Lhs, *this, sm, meta, {.Dest = mem_utils::MoveDest::kStaysInFrame});
  }

  // Check the generic and function arguments, the latter
  // knowing the target (whether it pins its borrows). A call
  // resolved per pack length ("_ResolveOpenSpread") uses its
  // arguments as written: the spread pack is moved into it once,
  // whatever length it turns out to be; the per-length calls only
  // decided the overloads, and take nothing.
  GnArgGroup->Stage8_CheckMemory(sm, meta);
  FnArgGroup->CheckMemoryFor(*this, sm, meta);
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  //
  IMPORT_UTILS_AND_UID;

  // Only a template spreads an open tuple, and a template with a
  // pack is never emitted: each instance has a tuple and resolved
  // the call as written.
  if (_OpenSpreadType != nullptr) {
    Ice(*this, *sm.CurrentScope, "a call spreading a pack of unknown length reached codegen");
  }

  // A "GenOnce" makes its frame, then reads what it yielded.
  if (_OnceLet != nullptr) {
    _OnceLet->Stage11_CodeGen(sm, meta, ctx);
    return _OnceRes->Stage11_CodeGen(sm, meta, ctx);
  }

  // A spread argument that is no place is evaluated once, before anything else the call evaluates.
  FnArgGroup->GenerateSpreadTemps(sm, meta, ctx);

  // For folding, generate the code for the folded
  // transformations and combine into single block.
  // Each is generated in place, from a clone so the fold can be
  // generated again, and their results make up the tuple the fold
  // is typed as. An inner scope built here to hold them would step
  // the scope walk into a scope that was never created.
  if (Fold != nullptr) {
    _SkipFoldArgsScope(sm);
    for (auto const &temp : _FoldTemps) { temp->Stage11_CodeGen(sm, meta, ctx); }
    auto results = Vec<llvm::Value*>();
    for (auto const &ast : _FoldedAsts) { results.emplace_back(AstClone(ast)->Stage11_CodeGen(sm, meta, ctx)); }
    codegen::EmitOuterDrops(_Drops.Fold, *this, sm, meta, ctx);

    // A fold of a function returning "Void" is "Void" itself ("_FoldIsVoid"), not a tuple of them.
    const auto tuple_ref = InferTypeRef(sm, meta).WithoutConvention();
    if (type_predicates::IsTypeVoid(tuple_ref, *sm.CurrentScope)) { return codegen::VoidStructValue(ctx); }
    const auto tuple_sym = tuple_ref.Symbol;
    const auto tuple_llvm_type = codegen::GetLlvmTypeOf(tuple_ref, ctx);
    if (tuple_llvm_type == nullptr or not tuple_llvm_type->isStructTy()) { return nullptr; }
    auto fields = Vec<Pair<unsigned, llvm::Value*>>();
    for (auto i = 0uz; i < results.size(); ++i) {
      if (results[i] == nullptr or codegen::IsValuelessType(results[i]->getType())) { continue; }
      fields.emplace_back(codegen::GetPhysicalFieldIndex(*tuple_sym->LlvmInfo, i), results[i]);
    }
    return codegen::BuildAggregateInMemory(tuple_llvm_type, std::move(fields), "fold", ctx);
  }

  // Closure calls: the left-hand side is a closure value, a
  // FunXXX type, which lowers to a { fn_ptr, env_ptr } pair.
  // Extract the two pointers and call through fn_ptr,
  // prepending the environment pointer (the closure function
  // is compiled as "(env*, ...params) -> ret").
  if (_Indirect.has_value()) {
    const auto ptr_ty = ctx.Builder.getPtrTy();
    const auto closure_val = Lhs->Stage11_CodeGen(sm, meta, ctx);

    // The lhs' static type determines the physical field indices
    // of "{ fn_ptr, env_ptr }": a plain "FunXXX" has no extra
    // fields, but a class that superimposes one may declare its
    // own attributes too, and the "spp" layout can reorder any of
    // them - "GetPhysicalFieldIndex" maps back from the fixed
    // declared prefix (0, 1) to wherever they actually ended up.
    const auto lhs_type_sym = _Indirect->Callee->Symbol;
    const auto fn_ptr_idx = codegen::GetPhysicalFieldIndex(*lhs_type_sym->LlvmInfo, 0);
    const auto env_ptr_idx = codegen::GetPhysicalFieldIndex(*lhs_type_sym->LlvmInfo, 1);

    // The lhs is the { fn_ptr, env_ptr } value directly, or for
    // a borrowed closure, a pointer to it, so read the fields
    // accordingly.
    auto fn_ptr = static_cast<llvm::Value*>(nullptr);
    auto env_ptr = static_cast<llvm::Value*>(nullptr);
    if (_Indirect->Borrowed) {
      const auto closure_ty = llvm::cast<llvm::StructType>(codegen::GetLlvmTypeOf(*_Indirect->Callee, ctx));
      fn_ptr = ctx.Builder.CreateLoad(
        ptr_ty, ctx.Builder.CreateStructGEP(closure_ty, closure_val, fn_ptr_idx, "closure.fn_ptr.ptr"),
        "closure.fn_ptr");
      env_ptr = ctx.Builder.CreateLoad(
        ptr_ty, ctx.Builder.CreateStructGEP(closure_ty, closure_val, env_ptr_idx, "closure.env_ptr.ptr"),
        "closure.env_ptr");
    }
    else {
      fn_ptr = ctx.Builder.CreateExtractValue(closure_val, {fn_ptr_idx}, "closure.fn_ptr");
      env_ptr = ctx.Builder.CreateExtractValue(closure_val, {env_ptr_idx}, "closure.env_ptr");
    }

    // Generate the argument values, prepending the environment
    // pointer.
    auto closure_args = _AdaptedArgs(*_OverloadInfo->Proto, nullptr, sm, meta, ctx);
    closure_args.insert(closure_args.begin(), env_ptr);

    // Reconstruct the closure's function type
    // ("(env*, ...params) -> ret") to call through the pointer.
    auto closure_param_tys = closure_args
      | genex::views::transform([](auto const &v) { return v->getType(); })
      | genex::to<Vec>();

    // The value returns what its own function type's "Out" is, which can be narrower than what the call is typed as:
    // called through a constraint ("F: FunMov[(T,), Opt[U]]"), a closure answering "Some[U]" is widened into the
    // "Opt[U]" asked for. So it is read off the value's type here, not the type the call resolved through.
    const auto expected_ret_ref = InferTypeRef(sm, meta);
    auto actual_ret_ref = expected_ret_ref;
    auto const &fn_sup = *_Indirect->FnSup;
    if (fn_sup.Symbol != nullptr) {
      if (const auto out = fn_sup.Symbol->TypeArgRef("Out"); out.Symbol != nullptr) { actual_ret_ref = out; }
    }

    const auto closure_ret_ty = codegen::DeclaredReturnType(codegen::GetLlvmTypeOf(actual_ret_ref, ctx), ctx);
    const auto closure_fn_ty = llvm::FunctionType::get(
      closure_ret_ty, closure_param_tys, false);

    // Calling a "FunMov" held by value consumes it, so nothing
    // drops it afterwards: its environment is released here, as
    // "FunMov::drop" would. Whether there is storage to free is
    // read from the environment itself: a "FunRef" passed as a
    // "FunMov" still has its environment on the caller's stack.
    // A call returning Void cannot be given a name (llvm forbids
    // naming void values), and its value is the one "Void" value;
    // any other is coerced to its slot.
    const auto is_void = closure_ret_ty->isVoidTy();
    const auto closure_call = ctx.Builder.CreateCall(
      closure_fn_ty, fn_ptr, closure_args, codegen::CfiFnCallBundles(fn_sup, ctx),
      is_void ? Str() : "closure.call");

    // A value of a closure's own type holds that closure's function, which the
    // call is made direct to once the modules are linked ("DirectClosureCalls").
    codegen::StampClosureCall(*closure_call, *_Indirect->Callee);
    const auto consumes_closure = not _Indirect->Borrowed and _Indirect->Conv == ConventionTag::MOV;
    if (consumes_closure and not ctx.Builder.GetInsertBlock()->hasTerminator()) {
      codegen::EmitReleaseClosureEnv(env_ptr, ctx);
    }
    if (is_void) { return codegen::VoidStructValue(ctx); }
    return codegen::CoerceToSlot(
      closure_call, expected_ret_ref, actual_ret_ref, sm, "closure.ret", ctx);
  }

  // The target, declared into the module the call is emitted into (and declared at all first, for an instance only
  // this call reached: "FnOf").
  const auto llvm_func = codegen::FnOf(*ResolvedProto(), sm, ctx);

  // The arguments have already been reordered to match the
  // parameters, so the two line up index for index.
  auto llvm_func_args = _AdaptedArgs(*ResolvedProto(), llvm_func->getFunctionType(), sm, meta, ctx);

  // A call through a "dyn" type: the receiver is "{data, vtable}"; "self" is the data pointer, and the function called
  // is the receiver's type's copy, in the method's slot of its vtable. The copy has the declared method's signature
  // ("self" a pointer either way), so the call is typed as a call to that.
  const auto callee_ty = llvm_func->getFunctionType();
  auto callee = static_cast<llvm::Value*>(llvm_func);
  auto bundles = Vec<llvm::OperandBundleDef>();
  if (_DynSlot.has_value()) {
    const auto pair = llvm_func_args[0];
    llvm_func_args[0] = ctx.Builder.CreateExtractValue(pair, {0}, "dyn.data");
    callee = codegen::LoadVtableSlot(
      pair, analyse::utils::dyn_dispatch::kVtableHeaderSlots + *_DynSlot, ctx.Builder.getPtrTy(),
      "dyn.fn", ctx);
    bundles = codegen::CfiDynCallBundles(analyse::utils::dyn_dispatch::SlotSignature(*_OverloadInfo->Proto), ctx);
  }

  // A builtin whose lowering has to sit in this function's own code (a branch
  // hint) is lowered here, not called. For example, "likely" doesn't even have
  // an llvm lowered body, it is a callsite modifier masquerading as a function
  // call.
  if (const auto lowered = ResolvedProto()->Impl->To<FunctionImplementationLoweredAst>(); lowered != nullptr) {
    if (const auto builtin = lowered->Builtin(); builtin != nullptr and builtin->CallSiteImpl) {
      return builtin->CallSiteImpl(llvm_func_args, ctx);
    }
  }

  // The callee's convention may take an argument in another form
  // than its value (a C struct through a copy, say).
  auto const &callee_abi = codegen::AbiOf(*ResolvedProto());
  callee_abi.AdaptArgs(*llvm_func, llvm_func_args, ctx);

  // Create the call instruction (a call returning Void cannot be given a name - llvm forbids naming void
  // values). Its value is the one "Void" value, so no "void" value leaves the call.
  // A "GenOnce" ramp runs to its "gen", filling a frame record this function holds: the generator's value.
  if (_IsFrameCall) {
    return codegen::EmitOnceCall(callee_ty, callee, std::move(llvm_func_args), bundles, ctx);
  }
  const auto is_void = llvm_func->getReturnType()->isVoidTy();
  const auto llvm_raw_call = ctx.Builder.CreateCall(
    callee_ty, callee, llvm_func_args, bundles, is_void ? Str() : "call");
  if (is_void) { return codegen::VoidStructValue(ctx); }

  // The callee's convention may return another form than the value
  // (a C one-field struct as its scalar); the caller's is the value.
  const auto llvm_call = callee_abi.AdaptReturn(
    llvm_raw_call, codegen::GetLlvmTypeOf(InferTypeRef(sm, meta), ctx), ctx);

  // No "CoroElideSafe": it promises llvm the callee's frame lives no longer than the calling coroutine's, which then
  // holds it in one slot per call site ("CoroAnnotationElide"). A coroutine may yield, store or return a generator it
  // made, so two from one site overwrote each other and outlived the slot (note "coro-elide-safe-unsound"). Frames
  // whose lifetime llvm can prove are still elided ("CoroElide").

  return llvm_call;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_WriteBackMutArgs(
  Vec<Pair<Shared<IdentifierAst>, ExpressionAst*>> const &mut_places, ScopeManager &sm,
  CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Each "&mut" argument's place takes the value the callee left
  // its parameter with, as an assignment to it would.
  for (auto const &[name, place] : mut_places) {
    auto value = meta.CompTimeCall.FnArgs.contains(name) ? std::move(meta.CompTimeCall.FnArgs[name]) : nullptr;
    if (value == nullptr) { continue; }
    const auto place_sym = sm.CurrentScope->FindVarSymbolOutermost(*place).first;
    if (place->To<IdentifierAst>() != nullptr) {
      place_sym->CompTimeValue = std::move(value);
    }
    else if (regions::IsAttr(*place, sm)) {
      comp_time_intrinsics::SetCompTimeAttrValue(
        *place_sym->OwnCompTimeValue()->To<ObjectInitializerAst>(), *place, std::move(value), sm);
    }
    else {
      Raise<SppInvalidCompTimeOperationError>(ERR_ARGS(*place));
    }
  }
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::EvaluateCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // A call folded before its own stage 7 (a comp default folded where it is used) is resolved here, once.
  if (not _OverloadInfo.has_value()) { Stage7_AnalyseSemantics(sm, meta); }

  // Get the function prototype and resolve it.
  auto *const fn_proto = _OverloadInfo->Proto->GetNonGnImpl();
  RaiseIf<SppCompTimeConstantError>(
    fn_proto->TokCmp == nullptr,
    ERR_ARGS(*this));

  // Todo: For now, don't allow folding in comptime.
  RaiseIf<SppCompTimeConstantError>(
    Fold != nullptr,
    ERR_ARGS(*Fold));

  // Create the argument map for the function to use: stage 7 left one keyword argument per parameter
  // ("ElaborateCall"), the receiver of a method call included. An argument given to a "&mut" parameter is a copy of
  // its value, so the place it came from is kept, to be given the value the callee leaves it with.
  auto args = Vec<Pair<Shared<IdentifierAst>, Unique<ExpressionAst>>>();
  auto mut_places = Vec<Pair<Shared<IdentifierAst>, ExpressionAst*>>();
  const auto params = fn_proto->FnParamGroup->GetAllParams();
  for (auto *arg : FnArgGroup->GetAllArgs()) {
    // The one positional argument left is a "Void" one no parameter took ("ElaborateCall" keeps it for what it does at
    // run time): no argument, and a comp-time call has nothing for it to do.
    auto const *const kw_arg = arg->To<FunctionCallArgumentKeywordAst>();
    if (kw_arg == nullptr) { continue; }
    auto name = kw_arg->Name;
    const auto param = genex::find_if(params, [&](auto const *p) {
      const auto param_name = p->ExtractName();
      return param_name != nullptr and *param_name == *name;
    });
    const auto conv = param != params.end() ? ParamConvention(**param) : nullptr;
    if (conv != nullptr and conv->To<ConventionMutAst>() != nullptr) {
      mut_places.emplace_back(name, arg->Val.get());
    }
    arg->EvaluateCompTime(sm, meta);
    args.emplace_back(std::move(name), std::move(meta.CompTimeResult));
  }
  auto fn_arg_map = decltype(meta.CompTimeCall.FnArgs)();
  auto gn_arg_type_map = decltype(meta.CompTimeCall.GnTypeArgs)();
  auto gn_arg_comp_map = decltype(meta.CompTimeCall.GnCompArgs)();
  auto gn_comp_values = decltype(meta.CompTimeCall.GnCompValues)();

  // The template's body is what is folded, and it names a pack as a whole ("xs.0"), where the call passes each element
  // as the instantiation's parameter for it ("xs#0"): so the pack is bound to the tuple of its elements' values.
  auto const *const variadic = fn_proto->FnParamGroup->GetVariadicParam();
  auto pack_elems = Vec<Unique<ExpressionAst>>();
  for (auto &&[name, val] : args) {
    if (variadic != nullptr
      and name->Val == analyse::utils::packs::PackElementName(*variadic->ExtractName(), pack_elems.size())) {
      pack_elems.emplace_back(std::move(val));
      continue;
    }
    fn_arg_map[name] = std::move(val);
  }
  if (variadic != nullptr) {
    fn_arg_map[variadic->ExtractName()] = MakeUnique<TupleLiteralAst>(nullptr, std::move(pack_elems), nullptr);
  }

  // A call inside a template's body being folded is written in the template's
  // terms ("Self::zero()" in "SizedFloatingPoint[w]"): its types are read with
  // what the folded call bound the template's parameters to.
  thread_local auto cmp_template_bindings = analyse::scopes::GenericSubst();
  const auto in_folded = [&](analyse::scopes::TypeId id) {
    return cmp_template_bindings.IsEmpty() ? id : analyse::scopes::SubstituteTypeId(id, cmp_template_bindings);
  };
  for (auto &&gn_arg : GnArgGroup->GetTypeArgs()) {
    gn_arg_type_map.emplace_back(MakeShared<TypeRef>(
      TypeRef::Of(in_folded(sm.CurrentScope->TypeIdOf(*gn_arg->TypeVal)), *sm.CurrentScope)));
  }

  // What "Self" stands for at this call goes after the call's own
  // type arguments: a builtin with none of its own reads the type
  // it was called on from it ("S32::zero()" is an "S32").
  const auto self_id = _OverloadInfo->SelfId != nullptr ? in_folded(_OverloadInfo->SelfId) : nullptr;
  if (self_id != nullptr) {
    gn_arg_type_map.emplace_back(MakeShared<TypeRef>(TypeRef::Of(self_id, *sm.CurrentScope)));
  }

  // Each comp argument by the parameter it binds ("type_resolution::
  // ParamsBoundByArgs"): its keyword's, or, given by position, the
  // next comp parameter. A variadic parameter takes several, so
  // none of them binds it by name.
  auto const &all_args = GnArgGroup->Args;
  const auto bound = type_resolution::ParamsBoundByArgs(all_args, fn_proto->GnParamGroup->Params);
  for (auto i = 0uz; i < all_args.size(); ++i) {
    if (not all_args[i]->IsCompArg()) { continue; }
    gn_arg_comp_map.emplace_back(sm.CurrentScope->CompIdOf(*all_args[i]->CompVal));
    if (auto const *const param = bound[i]; param != nullptr and not param->IsVariadic()) {
      gn_comp_values.emplace_back(IdentifierAst::FromType(*param->Name), gn_arg_comp_map.back());
    }
  }

  // Resolve the function with the arguments. The first call to
  // be folded is the one the user wrote, and the calls it makes
  // report their errors there rather than inside std.
  const auto owner = Source.OriginalExpr;
  const auto *const outer_site = meta.CompTimeCallSite;

  // Each nested call is a nested evaluation on the compiler's
  // own stack, so recursion that never bottoms out has to be
  // stopped here, rather than left to overflow it.
  thread_local auto cmp_call_depth = 0uz;
  constexpr auto kMaxCompTimeCallDepth = 1000uz;
  const auto depth_guard = spp::utils::functions::ScopedAssign(cmp_call_depth, cmp_call_depth + 1);
  RaiseIf<SppInvalidCompTimeOperationError>(
    cmp_call_depth > kMaxCompTimeCallDepth,
    ERR_ARGS(outer_site != nullptr ? *outer_site : *owner));
  {
    const auto _meta_guard = MetaGuard(meta);
    if (outer_site == nullptr) { meta.CompTimeCallSite = owner; }
    meta.CompTimeCall.FnArgs = std::move(fn_arg_map);
    meta.CompTimeCall.GnTypeArgs = std::move(gn_arg_type_map);
    meta.CompTimeCall.GnCompArgs = std::move(gn_arg_comp_map);
    meta.CompTimeCall.GnCompValues = std::move(gn_comp_values);
    fn_proto->AnalyseAhead(*owner, sm, meta);
    auto *const fn_scope = fn_proto->GetAstScope();
    auto tm = sm.NewManagerAt(FromPtr(not fn_scope->Children.empty() ? fn_scope->Children[0].get() : fn_scope));

    // The template's own "Self" (its sup's type, in the sup's parameters) matched against the concrete one, for the
    // calls in its body. Each fold binds afresh, and the caller's bindings are back once it returns.
    auto bindings = analyse::scopes::GenericSubst();
    if (self_id != nullptr) {
      if (const auto tmpl_self = fn_scope->FindEnclosingSelfType(); tmpl_self != nullptr) {
        ignore = analyse::scopes::UnifyTypeIds(
          self_id, fn_scope->TypeIdOf(*tmpl_self), *sm.CurrentScope, *fn_scope, bindings, false, false);
      }
    }
    const auto bindings_guard = spp::utils::functions::ScopedAssign(cmp_template_bindings, std::move(bindings));
    meta.CompTimeResult = nullptr;
    fn_proto->Impl->EvaluateCompTime(tm, meta);
    _WriteBackMutArgs(mut_places, sm, meta);
  }

  // A "Void" call's value is "Void()", its one value: its body sets none (no "ret", or a bare one), and whatever its
  // last statement left is not its value.
  if (type_predicates::IsTypeVoid(InferTypeRef(sm, meta), *sm.CurrentScope)) {
    meta.CompTimeResult = MakeUnique<ObjectInitializerAst>(
      InferType(sm, meta), ObjectInitializerArgumentGroupAst::NewEmpty());
  }

  // Every function reaches comp-time resolution through here,
  // so this is where an integer result is checked against what
  // its type can hold. A comp-time result that does not fit
  // carries its exact value as text ("OverflowText") rather
  // than having wrapped. Checked per call to catch overflow.
  auto const &site = outer_site != nullptr ? *outer_site : *owner;
  if (const auto int_result =
    meta.CompTimeResult != nullptr ? meta.CompTimeResult->To<IntegerLiteralAst>() : nullptr) {
    int_result->ValidateBounds(site);
  }
  else if (const auto flt_result =
    meta.CompTimeResult != nullptr ? meta.CompTimeResult->To<FloatLiteralAst>() : nullptr) {
    flt_result->ValidateBounds(site);
  }

}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  IMPORT_UTILS;
  //
  using generate::common_types::TupleType;

  // For function folding, collect a tuple of all return types; over an open pack, its open tuple; "Void" for a callee
  // returning it.
  if (_FoldIsVoid) {
    auto void_type = generate::common_types::VoidType(Fold->PosStart());
    void_type->Stage7_AnalyseSemantics(sm, meta);
    return void_type;
  }
  if (_OpenFoldType != nullptr) { return AstCloneShared(_OpenFoldType); }
  if (Fold != nullptr) {
    auto folded_return_types = _FoldedAsts
      | genex::views::transform([&sm, &meta](auto const &ast) { return ast->InferType(sm, meta); })
      | genex::to<Vec>();
    auto tuple_type = TupleType(0, std::move(folded_return_types));

    // Analysed as every other path's result is, so the tuple has a symbol for whoever resolves it.
    tuple_type->Stage7_AnalyseSemantics(sm, meta);
    return tuple_type;
  }

  // Built once per scope it is spelled in, and handed out as a node of its own: callers modify the type they are given.
  if (_Inferred != nullptr and _InferredIn == sm.CurrentScope) { return AstCloneShared(_Inferred); }

  // A call resolved per pack length has the type those calls agreed on.
  if (_OpenSpreadType != nullptr) { return AstCloneShared(_OpenSpreadType); }

  // Get the function return type from the overload.
  auto const &proto = *_OverloadInfo->Proto;
  auto ret_type = proto.ReturnType;

  // An instantiation whose arguments name a parameter it binds returns by identity, as does one naming "Self", keyed
  // where the overload is; "Self" is what the call decided it stands for ("PassedOverload::SelfId"). Spelled where the
  // call is, whose parameters those are.
  const auto ret_id = self_type::TypeIdWithSelf(
    proto.InstanceReturnTypeId, *ret_type, FromPtr(_OverloadInfo->OverloadScope), _OverloadInfo->SelfId);
  if (ret_id != nullptr) {
    if (auto spelled = sm.CurrentScope->TypeAstOf(ret_id); spelled != nullptr) {
      // Analysed, as every other path's result is, so an instantiation this scope has not made yet has a symbol for
      // whoever resolves it: an open one is only made by analysing it ("Res[K[A], E]" in a template, from a "Res[Self,
      // E]" called through "K[A]"). One filed under its identity here is made already (the stamps it is spelled with
      // carry what analysis would record).
      if (ret_id->HasSelf or sm.CurrentScope->FindTypeSymbolById(ret_id) == nullptr) {
        spelled->Stage7_AnalyseSemantics(sm, meta);
      }
      ret_type = std::move(spelled);
    }
  }

  // Otherwise, if there is a scope present (non-closure),
  // then fully qualify the return type.
  else if (_OverloadInfo->OverloadScope != nullptr and not ret_type->IsSelfType()) {
    auto ret_sym = _OverloadInfo->OverloadScope->FindTypeSymbol(FromPtr(ret_type.get()));
    if (ret_sym == nullptr) { ret_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(ret_type.get())); }
    if (ret_sym != nullptr) { ret_type = ret_sym->FqName(); }
  }

  // For GenOnce coroutines, automatically resume the coroutine and return the "Yield" type.
  if (_IsCoroAndAutoResume) {
    const auto yield_ref = marker_sups::GenYieldOf(marker_sups::FindGenSup(
      TypeRef::Of(*ret_type, *sm.CurrentScope), *sm.CurrentScope,
      *Lhs, [&] { return ret_type; }, "function call"));
    // Read off the generator's identity, shared by every spelling of it, so it points at the return type the callee
    // wrote.
    ret_type = TypeAst::WithSourceSpanAt(yield_ref.AstIn(*sm.CurrentScope), *proto.ReturnType);
  }

  _Inferred = AstCloneShared(ret_type);
  _InferredIn = sm.CurrentScope;
  return AstCloneShared(ret_type);
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  IMPORT_UTILS;
  if (_OpenSpreadType != nullptr) { return TypeRef::Of(*_OpenSpreadType, *sm.CurrentScope); }
  // The plain case answers from the return type's identity read once where the call is ("Scope::ReadIn"), as
  // "InferType"'s name resolves from here, without building and analysing a copy of the name every time; the call's
  // own analysis has already made sure the instantiation exists. A folded call, a coroutine auto-resumed, and a return
  // type written in terms of "Self" build the type they return, so they are inferred as one - as is any return type
  // whose instantiation is not filed under that identity here.
  if (Fold == nullptr and not _IsCoroAndAutoResume and _OverloadInfo->OverloadScope != nullptr) {
    // The return type by identity, "Self" what the call decided, as "InferType" reads it: an instantiation's own, or
    // one written naming "Self" keyed where the overload is ("Res[Self, E]" called through "K[A]" in a template).
    auto const &proto = *_OverloadInfo->Proto;
    if (const auto ret_id = self_type::TypeIdWithSelf(
        proto.InstanceReturnTypeId, *proto.ReturnType, FromPtr(_OverloadInfo->OverloadScope), _OverloadInfo->SelfId);
      ret_id != nullptr) {
      if (not ret_id->HasSelf) {
        if (const auto read = TypeRef::Of(ret_id, *sm.CurrentScope); read.Symbol != nullptr) {
          return read;
        }
      }
      return TypeRef::Of(*InferType(sm, meta), *sm.CurrentScope);
    }
    auto const &ret_type = proto.ReturnType;
    if (not type_predicates::DoesTypeNameSelf(*ret_type)) {
      auto *ret_sym = _OverloadInfo->OverloadScope->FindTypeSymbol(FromPtr(ret_type.get()));
      if (ret_sym == nullptr) { ret_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(ret_type.get())); }
      if (ret_sym != nullptr and ret_sym->Kind == TypeKind::Cls and ret_sym->Alias == nullptr
        and ret_sym->Convention == ConventionTag::MOV) {
        // Read in once, and no symbol when nothing is filed under it here (not the callee's, "Open" would keep).
        const auto read = TypeRef::Of(*ret_sym, *sm.CurrentScope, Nullopt, TypeRef::OnMissing::Null);
        if (read.Symbol != nullptr) { return read; }
      }
    }
  }
  return TypeRef::Of(*InferType(sm, meta), *sm.CurrentScope);
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::MarkAsAsync(
  Ast &async_token) -> void {
  _IsAsync = &async_token;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::HasReceiver() const -> bool {
  return _OverloadInfo.has_value() and _OverloadInfo->HasReceiver;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::IndirectCallee() const
  -> Opt<Pair<ExpressionAst*, ConventionTag>> {
  if (not _Indirect.has_value()) { return Nullopt; }
  return Pair<ExpressionAst*, ConventionTag>{Lhs, _Indirect->Conv};
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::IsReceiverArg(
  FunctionCallArgumentAst const &arg) const -> bool {
  return HasReceiver() and not FnArgGroup->Args.empty() and FnArgGroup->Args.front().get() == &arg;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::ResolvedProto() const -> FunctionPrototypeAst* {
  return _OverloadInfo.has_value() ? _OverloadInfo->Proto : nullptr;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::IsAsync() const -> bool {
  return _IsAsync != nullptr;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::MakesHolder() const -> bool {
  const auto target = ResolvedProto();
  return IsAsync() or (target != nullptr and target->IsCoroutine() and not _IsCoroAndAutoResume);
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_ArgValues(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) const
  -> Vec<Pair<FunctionCallArgumentAst*, llvm::Value*>> {
  // Every argument is generated where it is written, a "Void" one included, so
  // what it does happens; only the values are passed.
  auto out = Vec<Pair<FunctionCallArgumentAst*, llvm::Value*>>();
  out.reserve(FnArgGroup->Args.size());
  for (auto const &arg : FnArgGroup->Args) {
    const auto value = arg->Stage11_CodeGen(sm, meta, ctx);
    if (FunctionCallArgumentGroupAst::IsVoidArg(*arg, sm, meta)) { continue; }
    out.emplace_back(arg.get(), value);
  }
  return out;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_AdaptedArgs(
  FunctionPrototypeAst const &proto, llvm::FunctionType const *const fn_ty, ScopeManager &sm, CompilerMetaData &meta,
  codegen::LlvmCtx &ctx) const
  -> Vec<llvm::Value*> {
  IMPORT_UTILS_AND_UID;
  const auto &fn_params = proto.FnParamGroup->Params;

  // "Self" in a parameter's type is the owner, as it is in the declaration's own signature, else "Self or S32" widens
  // into "Var[Self, S32]" and the call mismatches it.
  auto const *const fn_scope = _OverloadInfo->OverloadScope;
  const auto owner = fn_scope->FindEnclosingSelfType();
  const auto owner_id = owner != nullptr ? fn_scope->TypeIdOf(*owner) : nullptr;
  auto llvm_func_args = Vec<llvm::Value*>();
  llvm_func_args.reserve(FnArgGroup->Args.size());

  const auto arg_values = _ArgValues(sm, meta, ctx);
  for (auto const &[p, arg_value] : arg_values | genex::views::enumerate) {
    auto [arg, llvm_arg] = arg_value;
    SPP_ASSERT(llvm_arg != nullptr);
    const auto arg_ref = arg->InferTypeRef(sm, meta);

    // The parameter's type by identity, keyed where the overload
    // lives and read from this scope, where the coercion compares
    // the two types. One with nothing filed under it here (a
    // generic still standing in for one) is not a variant this
    // call has to widen into anyway.
    const auto param_ref = p < fn_params.size()
      ? TypeRef::Of(
        analyse::scopes::SubstituteSelfId(fn_scope->TypeIdOf(*fn_params[p]->Type), owner_id), *sm.CurrentScope)
      : TypeRef();

    // Only a by-value parameter is ever widened. A borrowed one
    // receives a pointer to something that is already the variant,
    // so there is nothing to tag and copy - except a borrow of a
    // "dyn" type, which pairs the pointer with its type's vtable.
    const auto param_by_value = p < fn_params.size() and ParamConvention(*fn_params[p]) == nullptr;
    const auto param_dyn = param_ref.Symbol != nullptr
      and analyse::utils::type_predicates::IsTypeDynBorrow(param_ref, *sm.CurrentScope);

    if (param_ref.Symbol != nullptr and (param_by_value or param_dyn)) {
      llvm_arg = codegen::CoerceToSlot(llvm_arg, param_ref, arg_ref, sm, "arg.variant", ctx);
      SPP_ASSERT(llvm_arg != nullptr);
    }

    // Just because a argument type is a borrow, it doesn't mean
    // that the borrow is happening here. For example, if "x" is
    // "&X", that borrow can then be moved into "fun a(y: &X)" -
    // re don't re-borrow just because it's a borrow type.
    if (param_by_value and arg_ref.IsBorrowed()) {
      if (const auto llvm_arg_type = codegen::GetLlvmTypeOf(arg_ref.WithoutConvention(), ctx);
        llvm_arg_type != nullptr) {
        llvm_arg = ctx.Builder.CreateLoad(llvm_arg_type, llvm_arg, "arg.copy");
      }
    }

    // A "!" argument never exists, so the call is dead code, but
    // its operand still has to be the parameter's type. Taken from
    // the llvm function itself, which holds however the parameter
    // is written (a generic "sup" method's may not resolve here).
    if (arg_ref.IsNever) {
      const auto index = static_cast<unsigned>(llvm_func_args.size());
      const auto param_ty = fn_ty != nullptr
        ? index < fn_ty->getNumParams() ? fn_ty->getParamType(index) : nullptr
        : param_ref.Symbol != nullptr ? codegen::GetLlvmTypeOf(param_ref, ctx) : nullptr;
      if (param_ty != nullptr) { llvm_arg = llvm::PoisonValue::get(param_ty); }
    }

    llvm_func_args.emplace_back(llvm_arg);
  }
  return llvm_func_args;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_SkipFoldArgsScope(
  ScopeManager &sm) const -> void {
  if (_FoldArgsScope == nullptr) { return; }
  sm.MoveToNextScope();
  SPP_ASSERT(sm.CurrentScope == _FoldArgsScope);
  sm.SkipSubtree(*sm.CurrentScope);
  sm.MoveOutOfCurrentScope();
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_HandleFnFolding(
  ScopeManager &sm, CompilerMetaData &meta, Vec<Shared<IdentifierAst>> &unconsumed,
  bool &open) -> Vec<Unique<PostfixExpressionAst>> {
  IMPORT_UTILS;
  // The arguments folded over: each tuple, by its length, and each pack named whole (pack-design.md phase 7). A
  // closed pack is its elements' parameters ("xs#0", ...). An open pack or an open tuple ("t: Tup[Ts]") has no length
  // until its template is instantiated, so one call is checked, on its first element ("xs.0", "t.0"), and the fold
  // typed as an open tuple ("_OpenFoldType"). A spread would give each call every element (E125); with nothing to fold
  // over there is no length at all (E137).
  struct Folded {
    std::size_t Index;
    FunctionCallArgumentAst *Arg;
    Opt<std::size_t> Length;
    analyse::scopes::VariableSymbol const *Pack;
  };
  auto folded = Vec<Folded>();
  auto args_sm = sm.NewManagerAt(FromPtr(_FoldArgsScope));
  _OpenFolded.clear();
  for (auto [i, arg] : FnArgGroup->GetAllArgs() | genex::views::enumerate) {
    RaiseIf<SppSpreadInFoldError>(arg->IsSpread(), ERR_ARGS(*arg, *Fold));
    auto const *const name = arg->Val->To<IdentifierAst>();
    auto const *const pack = name != nullptr ? args_sm.CurrentScope->FindVarSymbol(FromPtr(name)) : nullptr;
    auto length = Opt<std::size_t>();
    if (pack != nullptr and pack->Pack.has_value()) {
      if (not pack->Pack->Open) { length = pack->Pack->Elements.size(); }
    }
    else {
      const auto arg_type = TypeRef::Of(*arg->InferType(args_sm, meta), *sm.CurrentScope).WithoutConvention();
      if (not type_predicates::IsTypeTuple(arg_type, *sm.CurrentScope)) { continue; }
      if (not type_compare::IsOpenTuple(arg_type, *sm.CurrentScope)) { length = arg_type.Symbol->TypeArgRefs().size(); }
    }
    if (not length.has_value() and name != nullptr) { _OpenFolded.emplace_back(AstClone(name)); }
    folded.push_back({i, arg, length, pack != nullptr and pack->Pack.has_value() ? pack : nullptr});
  }
  RaiseIf<SppFoldWithoutSequenceError>(folded.empty(), ERR_ARGS(*FnArgGroup, *Fold));

  // Folded together, a pack takes as many calls as it has elements, so every argument folded with one has as many
  // (E126); tuples alone fold to the shortest. Over anything open, the calls are the one checked.
  open = genex::any_of(folded, [](auto const &f) { return not f.Length.has_value(); });
  auto count = 1uz;
  if (not open) {
    count = genex::min_element(folded | genex::views::transform([](auto const &f) { return *f.Length; }) | genex::to<Vec>());
    if (genex::any_of(folded, [](auto const &f) { return f.Pack != nullptr; })) {
      for (auto const &f : folded) {
        RaiseIf<SppFoldLengthMismatchError>(
          f.Length != folded.front().Length,
          ERR_ARGS(*folded.front().Arg, *folded.front().Length, *f.Arg, *f.Length));
      }
    }
  }

  // Every call reads each argument, so each is evaluated once, in order, after the receiver ("HoistOnce"): a place
  // where it is, anything else into a temporary. A folded one each call reads its element off; any other each call
  // passes whole, as a binary fold's operand is read once ("make().m(xs, arg()).." runs "arg" once). A literal not
  // folded is left in each call: reading it again is the same value, and it takes its type from the parameter it is
  // given to ("f(xs, 1).." for a "U8"), which a temporary of its own would not.
  const auto all_args = FnArgGroup->GetAllArgs();
  const auto is_folded = [&](const std::size_t i) { return genex::any_of(folded, [i](auto const &f) { return f.Index == i; }); };
  auto reads = Vec<Shared<ExpressionAst>>(all_args.size());
  for (auto const &[i, arg] : all_args | genex::views::enumerate) {
    if (not is_folded(i) and arg->Val->To<LiteralAst>() != nullptr) { continue; }
    if (auto hoisted = expr_utils::HoistOnce(*arg->Val, "$fold", sm, meta); hoisted.Let != nullptr) {
      _FoldTemps.emplace_back(std::move(hoisted.Let));
      if (arg->Conv != nullptr or count == 0) { unconsumed.emplace_back(hoisted.Name); }
      reads[i] = std::move(hoisted.Name);
    }
  }

  // The "i"th call takes the "i"th element of each folded argument, and every other as it was read.
  auto transformed_asts = Vec<Unique<PostfixExpressionAst>>{};
  for (auto i = 0uz; i < count; ++i) {
    auto new_arg_group = AstClone(FnArgGroup);
    new_arg_group->SpreadTemps.clear();
    for (auto k = 0uz; k < reads.size(); ++k) {
      if (reads[k] != nullptr) { new_arg_group->Args[k]->Val = AstClone(reads[k]); }
    }
    for (auto j = 0uz; j < folded.size(); ++j) {
      auto &val = new_arg_group->Args[folded[j].Index]->Val;
      if (folded[j].Pack != nullptr and folded[j].Length.has_value()) {
        val = MakeUnique<IdentifierAst>(val->PosStart(), Str(folded[j].Pack->Pack->Elements[i]->Val));
        continue;
      }
      auto const &read = reads[folded[j].Index] != nullptr ? *reads[folded[j].Index] : *folded[j].Arg->Val;
      val = expr_utils::ElementAccess(read, i);
    }
    transformed_asts.emplace_back(
      PostfixExpressionAst::NewOverAnalysedLhs(AstClone(_FoldCallee.get()), _CallWith(std::move(new_arg_group))));
  }

  // Return the transformed asts.
  return transformed_asts;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::ReadExpr(
  analyse::scopes::ExprSubst const &sub) const -> Unique<PostfixExpressionOperatorAst> {
  IMPORT_UTILS;
  // Handle the generic type and comp arguments that
  // take part in the function call.
  auto gn_arg_group = AstClone(GnArgGroup);
  for (auto const &gn_arg : gn_arg_group->Args) {
    if (gn_arg->IsTypeArg()) {
      gn_arg->TypeVal = type_resolution::ReadType(*gn_arg->TypeVal, sub);
    }
    else if (gn_arg->IsCompArg()) {
      gn_arg->CompVal = AstClone(gn_arg->CompVal->ReadExpr(sub));
    }
  }

  // Handle the function runtime arguments too in the
  // same way.
  auto fn_arg_group = AstClone(FnArgGroup);
  for (auto const &fn_arg : fn_arg_group->Args) {
    fn_arg->Val = AstClone(fn_arg->Val->ReadExpr(sub));
  }

  // Move the substituted values into the new function
  // cast postfix operator AST.
  return MakeUnique<PostfixExpressionOperatorFunctionCallAst>(
    std::move(gn_arg_group), std::move(fn_arg_group), AstClone(Fold));
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::IsAllowedInDefault() const -> bool {
  // A call is allowed when its arguments are. Folding
  // isn't allowed here (too complex right now).
  return
    FnArgGroup->IsAllowedInDefault() and Fold == nullptr;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::OnceFrame() const -> IdentifierAst const* {
  return _OnceRes != nullptr ? _OnceRes->Lhs->To<IdentifierAst>() : nullptr;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::WalksOperand() const -> bool {
  // A method call checks its receiver as its "self" argument.
  return HasReceiver();
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_CallWith(
  Unique<FunctionCallArgumentGroupAst> group) const -> Unique<PostfixExpressionOperatorFunctionCallAst> {
  // What the parent set before this call's analysis carries over; nothing this call's analysis worked out does.
  auto call = MakeUnique<PostfixExpressionOperatorFunctionCallAst>(AstClone(GnArgGroup), std::move(group), nullptr);
  if (Source.OriginalExpr != this) { call->Source.OriginalExpr = Source.OriginalExpr; }
  call->_IsAsync = _IsAsync;
  return call;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_ResolveOpenSpread(
  const std::size_t spread_index, const std::size_t max_params,
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  auto const &spread = *FnArgGroup->Args[spread_index]->As<FunctionCallArgumentPositionalAst>();

  // Past "max_params" arguments only a variadic parameter takes
  // more, so every length up to there is a call of its own, and the
  // rest are one call: those elements and the remainder, still open.
  const auto lengths = max_params > spread_index ? max_params - spread_index : 0uz;
  const auto make = [&](const std::size_t length, const bool keep_rest) {
    auto args = Vec<Unique<FunctionCallArgumentAst>>();
    for (auto i = 0uz; i < spread_index; ++i) { args.emplace_back(AstClone(FnArgGroup->Args[i])); }
    for (auto n = 0uz; n < length; ++n) {
      args.emplace_back(MakeUnique<FunctionCallArgumentPositionalAst>(
        AstClone(spread.Conv), nullptr, expr_utils::ElementAccess(*spread.Val, n)));
    }
    if (keep_rest) { args.emplace_back(AstClone(FnArgGroup->Args[spread_index])); }
    for (auto i = spread_index + 1; i < FnArgGroup->Args.size(); ++i) {
      args.emplace_back(AstClone(FnArgGroup->Args[i]));
    }

    // The group keeps the written one's parentheses, so an error in
    // a length's call (no overload for the empty pack) points at the
    // call as written.
    auto group = AstClone(FnArgGroup);
    group->Args = std::move(args);
    auto call = _CallWith(std::move(group));
    call->_IsOpenSpreadRemainder = keep_rest;
    call->Lhs = Lhs;
    call->Stage7_AnalyseSemantics(sm, meta);
    return call;
  };
  for (auto n = 0uz; n < lengths; ++n) { _OpenSpreadAsts.emplace_back(make(n, false)); }
  _OpenSpreadAsts.emplace_back(make(lengths, true));

  // Every length is the same call to whoever uses its value, so the
  // overloads chosen must agree on what it returns.
  const auto ret_type = _OpenSpreadAsts.front()->InferType(sm, meta);
  for (auto i = 1uz; i < _OpenSpreadAsts.size(); ++i) {
    const auto other = _OpenSpreadAsts[i]->InferType(sm, meta);
    if (not type_compare::TypeEq(
      TypeRef::Of(*ret_type, *sm.CurrentScope), TypeRef::Of(*other, *sm.CurrentScope),
      *sm.CurrentScope, *sm.CurrentScope)) {
      Raise<SppTypeMismatchError>(ERR_ARGS(*this, *ret_type, *FnArgGroup, *other));
    }
  }
  _OpenSpreadType = ret_type;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_DeferredStaticAccess() const
  -> PostfixExpressionOperatorStaticMemberAccessAst* {
  auto *const callee = Lhs != nullptr ? Lhs->To<PostfixExpressionAst>() : nullptr;
  auto *const access = callee != nullptr ? callee->Op->To<PostfixExpressionOperatorStaticMemberAccessAst>() : nullptr;
  return access != nullptr and access->IsReceiverLeftToCall() ? access : nullptr;
}

auto spp::asts::PostfixExpressionOperatorFunctionCallAst::_InferStaticReceiver(
  PostfixExpressionOperatorStaticMemberAccessAst &access, ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  // Written as what the arguments infer, and analysed again. When nothing is inferred, it is analysed as written, no
  // longer left for the call, so its own error (E72) is the one reported.
  auto &callee = *Lhs->As<PostfixExpressionAst>();
  auto const &written = *callee.Lhs->As<TypeAst>();
  if (const auto self = overload_resolution::InferTemplateReceiver(*this, written, *access.Name, sm, meta);
    self != nullptr) {
    callee.Lhs = AstClone(self->WithSourceSpanOf(written));
  }
  else {
    access.MarkCalleeOfCall(false);
  }
  access.LeaveReceiverToCall(false);
  callee.Stage7_AnalyseSemantics(sm, meta);
}

SPP_MOD_END
