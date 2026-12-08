module;
#include <spp/macros.hpp>

module spp.codegen.llvm_case;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.destructure_utils;
import spp.analyse.utils.pattern_solver;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.utils.ice;
import spp.utils.uid;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::utils::pattern_solver, MatchPlan);
use_alias(spp::analyse::utils::pattern_solver, PathStep);
use_alias(spp::analyse::utils::pattern_solver, PatternCheck);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);

namespace spp::codegen {
  /// The address of the value at "path" in the subject at
  /// "subject_ptr": a payload behind its variant's discriminant; a
  /// field indexed through the type holding it (an array through
  /// itself, a tuple by position, anything else through its layout's
  /// field map, which reorders fields); and a field holding a borrow
  /// read through to what it borrows.
  static auto AddressAt(
    llvm::Value *subject_ptr, Vec<PathStep> const &path, Scope const &scope, LlvmCtx *ctx) -> llvm::Value*;
}

auto spp::codegen::AddressAt(
  llvm::Value *const subject_ptr, Vec<PathStep> const &path, Scope const &scope, LlvmCtx *const ctx) -> llvm::Value* {
  const auto uid = "." + spp::utils::Uid();
  auto ptr = subject_ptr;
  for (auto const &step : path) {
    SPP_ASSERT(step.Of.Symbol != nullptr);
    const auto llvm_of_ty = codegen::GetLlvmTypeOf(
      step.Of.WithoutConvention(), ctx);
    if (step.K == PathStep::Kind::Payload) {
      ptr = codegen::GetVariantPayloadPtr(ptr, llvm_of_ty, "case.pattern.payload" + uid, ctx);
      continue;
    }

    // A tuple's or an array's element by its position, a class's
    // field by its name's declaration index.
    const auto by_position = std::isdigit(static_cast<unsigned char>(step.Name->Val[0])) != 0;
    const auto index = by_position ? step.Index : analyse::utils::type_members::GetFieldIndexInType(*step.Of.Symbol, *step.Name);
    ptr = codegen::EmitPartPtr(
      llvm_of_ty, *step.Of.Symbol->LlvmInfo, ptr, index, analyse::utils::type_predicates::IsTypeArray(step.Of, scope),
      "case.pattern.part_ptr" + uid, ctx);
    if (step.Through) {
      ptr = ctx->Builder.CreateLoad(ctx->Builder.getPtrTy(), ptr, "case.pattern.through" + uid);
    }
  }
  return ptr;
}

auto spp::codegen::BindSubjectValue(
  MatchPlan const &plan, llvm::Value *llvm_subject,
  LlvmCtx *ctx) -> llvm::Value* {
  // The hidden borrow holds the subject's address: a borrowed
  // subject is one already; any other is stored in a slot of its
  // own, once, for the checks to index.
  SPP_ASSERT(plan.Subject != nullptr and llvm_subject != nullptr);
  const auto uid = "." + spp::utils::Uid();
  auto subject_ptr = llvm_subject;
  if (not plan.SubjectHeld.IsBorrowed()) {
    subject_ptr = LlvmEntrySpill(llvm_subject, "case.subject.value" + uid, ctx);
  }
  const auto slot = LlvmEntrySpill(subject_ptr, "case.subject" + uid, ctx);
  plan.Subject->LlvmInfo->Alloca = slot;
  return subject_ptr;
}

auto spp::codegen::EmitPatternChecks(
  MatchPlan const &plan,
  Vec<PatternCheck> const &checks, ScopeManager *sm,
  CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Each check in turn, against the subject the hidden borrow
  // points at; the first that fails skips the rest, so nothing
  // reads a payload its variant does not hold.
  if (checks.empty()) { return llvm::ConstantInt::getTrue(*ctx->Context); }
  SPP_ASSERT(plan.Subject != nullptr and plan.Subject->LlvmInfo->Alloca != nullptr);

  const auto uid = "." + spp::utils::Uid();
  const auto ptr_ty = ctx->Builder.getPtrTy();
  const auto func = ctx->Builder.GetInsertBlock()->getParent();
  const auto subject_ptr = ctx->Builder.CreateLoad(ptr_ty, plan.Subject->LlvmInfo->Alloca, "case.subject" + uid);

  const auto check_holds = [&](PatternCheck const &check) -> llvm::Value* {
    const auto at = AddressAt(subject_ptr, check.Path, *sm->CurrentScope, ctx);

    // A tag: the variant's discriminant is one of the members'.
    if (check.K == PatternCheck::Kind::Tag) {
      const auto variant_ty = codegen::GetLlvmTypeOf(check.Variant, ctx);
      const auto member_count = analyse::utils::type_members::VariantMemberRefs(check.Variant, *sm->CurrentScope).size();
      const auto tag = codegen::LoadVariantTag(at, variant_ty, member_count, "case.pattern.tag" + uid, ctx);
      auto holds = static_cast<llvm::Value*>(nullptr);
      for (const auto member : check.Members) {
        const auto is = ctx->Builder.CreateICmpEQ(
          tag, llvm::ConstantInt::get(codegen::GetVariantTagType(ctx), member), "case.pattern.is" + uid);
        holds = holds == nullptr ? is : ctx->Builder.CreateOr(holds, is, "case.pattern.is.any" + uid);
      }
      return holds;
    }

    // A literal: its hidden borrow points at the value, then its
    // "eq" call is generated.
    const auto slot = LlvmEntrySpill(at, "case.pattern.value" + uid, ctx);
    check.Value->LlvmInfo->Alloca = slot;
    return check.Call->Stage11_CodeGen(sm, meta, ctx);
  };

  // Every check but the last branches on to the next, or to "done"
  // as false; the last one's answer is the pattern's.
  const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "case.pattern.checked" + uid, func);
  auto failed_from = Vec<llvm::BasicBlock*>();
  for (auto k = 0uz; k + 1 < checks.size(); ++k) {
    const auto holds = check_holds(checks[k]);
    const auto next_bb = llvm::BasicBlock::Create(*ctx->Context, "case.pattern.check" + uid, func);
    failed_from.emplace_back(ctx->Builder.GetInsertBlock());
    ctx->Builder.CreateCondBr(holds, next_bb, done_bb);
    ctx->Builder.SetInsertPoint(next_bb);
  }
  const auto last = check_holds(checks.back());
  const auto last_bb = ctx->Builder.GetInsertBlock();
  ctx->Builder.CreateBr(done_bb);

  ctx->Builder.SetInsertPoint(done_bb);
  const auto phi = ctx->Builder.CreatePHI(
    llvm::Type::getInt1Ty(*ctx->Context), static_cast<unsigned>(failed_from.size() + 1), "case.pattern.holds" + uid);
  for (const auto bb : failed_from) { phi->addIncoming(llvm::ConstantInt::getFalse(*ctx->Context), bb); }
  phi->addIncoming(last, last_bb);
  return phi;
}

auto spp::codegen::EmitDestructureTemp(
  Shared<asts::IdentifierAst> const &tmp_name, llvm::Value *llvm_subject, asts::ExpressionAst *value,
  ScopeManager &sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void {
  // Give the temporary its own stack slot.
  const auto uid = "." + spp::utils::Uid();
  const auto sym = &analyse::utils::destructure_utils::DeclareDestructureTemp(*tmp_name, sm);

  const auto llvm_type = GetLlvmTypeOf(
    sym->TypeRefIn(*sm.CurrentScope).WithoutConvention(), ctx);
  SPP_ASSERT(llvm_type != nullptr);

  const auto alloca = LlvmEntryAlloca(
    llvm_type, "destructure.alloca" + uid, ctx);
  sym->LlvmInfo->Alloca = alloca;

  // Generate the value exactly once, into the temporary. The
  // expanded "let" statements then index the temporary.
  const auto _meta_guard = MetaGuard(meta);
  meta->AssignmentTarget = tmp_name;
  const auto llvm_val = llvm_subject != nullptr
    ? llvm_subject
    : value->Stage11_CodeGen(&sm, meta, ctx);
  ctx->Builder.CreateStore(llvm_val, alloca);
}
