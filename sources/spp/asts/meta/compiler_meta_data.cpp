module;
#include <spp/macros.hpp>

module spp.asts.meta.compiler_meta_data;
import spp.analyse.utils.body_facts;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::utils::body_facts, BodyFacts);

SPP_MOD_BEGIN
spp::asts::meta::CompilerMetaData::CompilerMetaData() :
  _OwnFacts(MakeShared<BodyFacts>()) {
  CurrentStage = CompilerStage::kNone;
  ResetContext();
  CompTimeResult = nullptr;
  LlvmGenerator = nullptr;
  TemporaryBase = 0;
  LlvmCaseTemporary = nullptr;
  LlvmCaseTemporaryType = nullptr;
  LlvmCaseResultType = nullptr;
}

auto spp::asts::meta::CompilerMetaData::ResetContext() -> void {
  ReturnTypeOverloadResolverType = nullptr;
  AssignmentTarget = nullptr;
  AssignmentTargetType = nullptr;
  AssignmentTargetSymbol = nullptr;
  FrameHome = nullptr;
  IgnoreMissingElseBranchForInference = false;
  CaseCondition = nullptr;
  CaseSubject = nullptr;
  CaseSubjectOnMatch = SubjectOnMatch::kKeep;
  InCompTimeValue = false;
  EnclosingFnScope = nullptr;
  Facts = _OwnFacts.get();
  EnclosingFnFlavour = nullptr;
  EnclosingFnKind = FnKind::kSubroutine;
  EnclosingFnRetType = nullptr;
  EnclosingFnSourceRetType = nullptr;
  ClosureRetJoin = nullptr;
  EnclosingFnCmp = nullptr;
  CurrentLambdaOuterScope = nullptr;
  LetStatementExplicitType = nullptr;
  LetStatementValue = nullptr;
  LetStatementFromUninitialized = false;
  EnclosingLoops.clear();
  SkipTypeAnalysisGnChecks = false;
  TypeAnalysisTypeScope = nullptr;
  AllowMoveDeref = false;
  LlvmEndBB = nullptr;
  LlvmAssignmentTarget = nullptr;
  LlvmCaseCondition = nullptr;
  LlvmPhi = nullptr;
  LlvmLoopStack = {};
  IgnoreAccessModifierViolations = false;
  SkipSubstitutedConstraintChecks = false;
  AllowBorrowedTypeArgs = false;
  AllowPackWhole = false;
  AllowNamespaceName = false;
  CompTimeCallSite = nullptr;
  DefaultValueScope = nullptr;
}

auto spp::asts::meta::CompTimeCallArgs::Swap(
  CompTimeCallArgs &other)
  -> void {
  FnArgs.swap(other.FnArgs);
  GnTypeArgs.swap(other.GnTypeArgs);
  GnCompArgs.swap(other.GnCompArgs);
  GnCompValues.swap(other.GnCompValues);
}

auto spp::asts::meta::CompTimeCallArgs::Clear() -> void {
  FnArgs.clear();
  GnTypeArgs.clear();
  GnCompArgs.clear();
  GnCompValues.clear();
}

auto spp::asts::meta::CompilerMetaData::ClearAssignmentTarget() -> void {
  AssignmentTarget = nullptr;
  AssignmentTargetType = nullptr;
  FrameHome = nullptr;
}

auto spp::asts::meta::CompilerMetaData::EnterFn(
  Opt<TokenAst&> flavour, Shared<TypeAst> ret_type, Shared<TypeAst> source_ret_type, Scope &scope) -> void {
  EnclosingFnFlavour = ToPtr(flavour);
  EnclosingFnKind = flavour.has_value() and flavour->TokenType == lex::SppTokenType::KW_COR
    ? FnKind::kCoroutine
    : FnKind::kSubroutine;
  EnclosingFnRetType = std::move(ret_type);
  EnclosingFnSourceRetType = std::move(source_ret_type);
  ClosureRetJoin = nullptr;
  EnclosingFnScope = &scope;
  DefaultValueScope = nullptr;
}

auto spp::asts::meta::CompilerMetaData::Save(const bool heavy) -> void {
  // Reuse a parked slot at this depth if one exists, otherwise grow the pool by one. Copy-assigning into an existing
  // slot reuses its buffers (maps/vecs) rather than allocating a fresh state, and the pool is never shrunk so the
  // storage persists across cycles. `CompTimeCall` is moved out (each guard starts with none); `CompTimeResult` is not
  // tracked. The function context is only taken for a heavy guard, the one restore that puts it back.
  if (_Depth == _History.size()) { _History.emplace_back(); }
  auto &s = _History[_Depth];
  ++_Depth;

  s.CurrentStage = CurrentStage;
  s.ReturnTypeOverloadResolverType = ReturnTypeOverloadResolverType;
  s.AssignmentTarget = AssignmentTarget;
  s.AssignmentTargetType = AssignmentTargetType;
  s.AssignmentTargetSymbol = AssignmentTargetSymbol;
  s.FrameHome = FrameHome;
  s.IgnoreMissingElseBranchForInference = IgnoreMissingElseBranchForInference;
  s.CaseCondition = CaseCondition;
  s.CaseSubject = CaseSubject;
  s.CaseSubjectOnMatch = CaseSubjectOnMatch;
  s.InCompTimeValue = InCompTimeValue;
  if (heavy) {
    s.EnclosingFnScope = EnclosingFnScope;
    s.Facts = Facts;
    s.EnclosingFnFlavour = EnclosingFnFlavour;
    s.EnclosingFnKind = EnclosingFnKind;
    s.EnclosingFnRetType = EnclosingFnRetType;
    s.EnclosingFnSourceRetType = EnclosingFnSourceRetType;
    s.ClosureRetJoin = ClosureRetJoin;
    s.EnclosingFnCmp = EnclosingFnCmp;
  }
  s.CurrentLambdaOuterScope = CurrentLambdaOuterScope;
  s.LetStatementExplicitType = LetStatementExplicitType;
  s.LetStatementValue = LetStatementValue;
  s.LetStatementFromUninitialized = LetStatementFromUninitialized;
  s.EnclosingLoops = EnclosingLoops;
  s.SkipTypeAnalysisGnChecks = SkipTypeAnalysisGnChecks;
  s.TypeAnalysisTypeScope = TypeAnalysisTypeScope;
  s.AllowMoveDeref = AllowMoveDeref;
  s.LlvmEndBB = LlvmEndBB;
  s.LlvmAssignmentTarget = LlvmAssignmentTarget;
  s.LlvmCaseCondition = LlvmCaseCondition;
  s.LlvmPhi = LlvmPhi;
  s.LlvmLoopStack = LlvmLoopStack;
  // Swapped rather than move-assigned. Move-assignment destroys what the parked slot already holds and then takes
  // this one's buffers, leaving both sides to allocate again next cycle - which is exactly what the pool is meant to
  // avoid. Swapping hands the slot the live contents and hands this side the slot's dead ones, and clearing those
  // frees the same objects at the same point a move-assignment would have, keeping the allocation on both sides.
  CompTimeCall.Swap(s.CompTimeCall);
  CompTimeCall.Clear();
  s.IgnoreAccessModifierViolations = IgnoreAccessModifierViolations;
  s.SkipSubstitutedConstraintChecks = SkipSubstitutedConstraintChecks;
  s.AllowBorrowedTypeArgs = AllowBorrowedTypeArgs;
  s.AllowPackWhole = AllowPackWhole;
  s.AllowNamespaceName = AllowNamespaceName;
  s.CompTimeCallSite = CompTimeCallSite;
  s.DefaultValueScope = DefaultValueScope;
  s.LlvmGenerator = LlvmGenerator;
  s.TemporaryBase = TemporaryBase;
  s.LlvmCaseTemporary = LlvmCaseTemporary;
  s.LlvmCaseTemporaryType = LlvmCaseTemporaryType;
  s.LlvmCaseResultType = LlvmCaseResultType;
}

auto spp::asts::meta::CompilerMetaData::Restore(const bool heavy) -> void {
  // Pop the top slot and move its owning fields back out. The slot is logically dead (the next Save overwrites it),
  // so stealing its shared_ptrs/maps/vecs avoids the atomic-refcount traffic and container copies that copy-assignment
  // would incur. Trivially-copyable fields are assigned directly.
  --_Depth;
  auto &state = _History[_Depth]; // *DO NOT* click "convert to structured bindings" (CLion) -- LAG
  CurrentStage = state.CurrentStage;
  ReturnTypeOverloadResolverType = std::move(state.ReturnTypeOverloadResolverType);
  AssignmentTarget = std::move(state.AssignmentTarget);
  AssignmentTargetType = std::move(state.AssignmentTargetType);
  AssignmentTargetSymbol = state.AssignmentTargetSymbol;
  FrameHome = state.FrameHome;
  IgnoreMissingElseBranchForInference = state.IgnoreMissingElseBranchForInference;
  CaseCondition = state.CaseCondition;
  CaseSubject = state.CaseSubject;
  CaseSubjectOnMatch = state.CaseSubjectOnMatch;
  InCompTimeValue = state.InCompTimeValue;
  if (heavy) {
    EnclosingFnScope = state.EnclosingFnScope;
    Facts = state.Facts;
    EnclosingFnFlavour = state.EnclosingFnFlavour;
    EnclosingFnKind = state.EnclosingFnKind;
    EnclosingFnRetType = std::move(state.EnclosingFnRetType);
    EnclosingFnSourceRetType = std::move(state.EnclosingFnSourceRetType);
    ClosureRetJoin = state.ClosureRetJoin;
    EnclosingFnCmp = state.EnclosingFnCmp;
  }
  CurrentLambdaOuterScope = state.CurrentLambdaOuterScope;
  LetStatementExplicitType = std::move(state.LetStatementExplicitType);
  LetStatementValue = state.LetStatementValue;
  LetStatementFromUninitialized = state.LetStatementFromUninitialized;
  EnclosingLoops = std::move(state.EnclosingLoops);
  SkipTypeAnalysisGnChecks = state.SkipTypeAnalysisGnChecks;
  TypeAnalysisTypeScope = state.TypeAnalysisTypeScope;
  AllowMoveDeref = state.AllowMoveDeref;
  LlvmEndBB = state.LlvmEndBB;
  LlvmAssignmentTarget = state.LlvmAssignmentTarget;
  LlvmCaseCondition = state.LlvmCaseCondition;
  LlvmPhi = state.LlvmPhi;
  LlvmLoopStack = std::move(state.LlvmLoopStack);
  CompTimeCall.Swap(state.CompTimeCall);
  state.CompTimeCall.Clear();
  // Note: CompTimeResult deliberately omitted here, allowing to pass back up.
  IgnoreAccessModifierViolations = state.IgnoreAccessModifierViolations;
  SkipSubstitutedConstraintChecks = state.SkipSubstitutedConstraintChecks;
  AllowBorrowedTypeArgs = state.AllowBorrowedTypeArgs;
  AllowPackWhole = state.AllowPackWhole;
  AllowNamespaceName = state.AllowNamespaceName;
  CompTimeCallSite = state.CompTimeCallSite;
  DefaultValueScope = state.DefaultValueScope;
  LlvmGenerator = state.LlvmGenerator;
  TemporaryBase = state.TemporaryBase;
  LlvmCaseTemporary = state.LlvmCaseTemporary;
  LlvmCaseTemporaryType = std::move(state.LlvmCaseTemporaryType);
  LlvmCaseResultType = std::move(state.LlvmCaseResultType);
}

spp::asts::meta::MetaGuard::MetaGuard(
  CompilerMetaData &meta,
  const bool heavy) :
  _Meta(&meta),
  _Heavy(heavy) {
  _Meta->Save(_Heavy);
}

spp::asts::meta::MetaGuard::~MetaGuard() {
  _Meta->Restore(_Heavy);
}

spp::asts::meta::CleanContextGuard::CleanContextGuard(
  CompilerMetaData &meta) :
  _Outer(meta, true) {
  meta.ResetContext();
}

SPP_MOD_END
