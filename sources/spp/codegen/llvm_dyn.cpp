module;
#include <spp/macros.hpp>

module spp.codegen.llvm_dyn;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.dyn_dispatch;
import spp.asts.function_prototype_ast;
import spp.asts.meta.compiler_meta_data;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_size;
import spp.codegen.llvm_target;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

auto spp::codegen::DynVtableFor(
  TypeRef const &concrete, TypeRef const &w, ScopeManager const &sm, LlvmCtx &ctx) -> llvm::Constant* {
  auto const &concrete_sym = *concrete.Symbol->AsBound();
  auto const &w_sym = *w.Symbol->AsBound();
  const auto concrete_name = mangle::MangleTypeName(concrete_sym);
  const auto name = "vtable." + concrete_name + ".dyn." + mangle::MangleTypeName(w_sym);
  if (const auto existing = ctx.Module->getNamedGlobal(name); existing != nullptr) { return existing; }

  auto const *const slots = analyse::utils::dyn_dispatch::VtableSlots(concrete, w);
  if (slots == nullptr) { Ice("no vtable was required for " + concrete_name + " as dyn " + mangle::MangleTypeName(w_sym)); }

  // The header: the helper destroying a value of the concrete type in place, declared here and given its body once
  // the module's own code is ("EmitDynDropThunks"), then the concrete type's size and alignment. The vtable's own
  // address is what identifies the type ("is_exactly").
  const auto ptr_ty = ctx.Builder.getPtrTy();
  const auto size_ty = TargetSizeType(*ctx.Context);
  const auto drop_name = "dyn.drop." + concrete_name;
  auto drop_fn = ctx.Module->getFunction(drop_name);
  if (drop_fn == nullptr) {
    drop_fn = llvm::Function::Create(
      DropFnType(ctx), llvm::GlobalValue::LinkOnceODRLinkage, drop_name, ctx.Module.get());
    drop_fn->setVisibility(llvm::GlobalValue::HiddenVisibility);
    drop_fn->addFnAttr(llvm::Attribute::NoUnwind);
    StampCfiDynSlot(*drop_fn, kDynDropSignature);
    ctx.DynDropThunks.emplace_back(analyse::scopes::BareOf(concrete.Id), drop_fn);
  }
  // The header, at "dyn_dispatch::kVtableDropSlot", "kVtableSizeSlot" and "kVtableAlignSlot".
  auto fields = Vec<llvm::Constant*>{
    drop_fn,
    llvm::ConstantInt::get(size_ty, SizeOf(sm, concrete)),
    llvm::ConstantInt::get(size_ty, AlignOf(sm, concrete))};

  // Each slot's copy, declared here if it is defined in another module; null for a slot the type has no copy of.
  for (auto *const slot : *slots) {
    const auto fn = slot != nullptr ? slot->GetLlvmFn() : Opt<LlvmFnWrapper const&>();
    if (not fn.has_value() or fn->Target == nullptr) {
      fields.push_back(llvm::ConstantPointerNull::get(ptr_ty));
      continue;
    }
    StampCfiDynSlot(*fn->Target, analyse::utils::dyn_dispatch::SlotSignature(*slot));
    fields.push_back(GetOrAddTargetIntoCurrentModule(*fn->Target, *ctx.Module));
  }

  // After the methods, the same type's vtable for each supertype "w" is upcast to ("dyn_dispatch::UpcastsOf").
  for (auto const &s : analyse::utils::dyn_dispatch::UpcastsOf(w)) { fields.push_back(DynVtableFor(concrete, s, sm, ctx)); }

  auto field_types = Vec<llvm::Type*>();
  for (auto const *const field : fields) { field_types.push_back(field->getType()); }
  const auto vtable_ty = llvm::StructType::get(*ctx.Context, field_types);
  const auto vtable = new llvm::GlobalVariable(
    *ctx.Module, vtable_ty, true, llvm::GlobalValue::LinkOnceODRLinkage,
    llvm::ConstantStruct::get(vtable_ty, fields), name);
  vtable->setVisibility(llvm::GlobalValue::HiddenVisibility);
  return vtable;
}

auto spp::codegen::LoadVtableSlot(
  llvm::Value *pair, const std::size_t index, llvm::Type *ty, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  const auto ptr_ty = ctx.Builder.getPtrTy();
  const auto vtable = ctx.Builder.CreateExtractValue(pair, {1}, name + ".vtable");
  const auto slot = ctx.Builder.CreateConstInBoundsGEP1_64(ptr_ty, vtable, index, name + ".slot");
  return ctx.Builder.CreateLoad(ty, slot, name);
}

auto spp::codegen::EmitDynDropThunks(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> void {
  // Each helper's body, in a function of its own: the builder's place and debug
  // location are put back after, and a helper has no debug scope, so none of
  // the caller's location may leak into it. Destroying one value may declare
  // another helper (a vtable built inside a destructor), so this runs until
  // none is left.
  const auto guard = llvm::IRBuilderBase::InsertPointGuard(ctx.Builder);
  while (not ctx.DynDropThunks.empty()) {
    const auto [id, fn] = ctx.DynDropThunks.back();
    ctx.DynDropThunks.pop_back();
    if (not fn->empty()) { continue; }
    ctx.Builder.SetInsertPoint(llvm::BasicBlock::Create(*ctx.Context, "entry", fn));
    ctx.Builder.SetCurrentDebugLocation(llvm::DebugLoc());
    EmitDrop(TypeRef::Of(id, *sm.CurrentScope), fn->getArg(0), sm, meta, ctx);
    ctx.Builder.CreateRetVoid();
  }
}
