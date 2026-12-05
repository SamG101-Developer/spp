module;
#include <spp/macros.hpp>
#include <spp/codegen/llvm_passes.hpp>

module spp.codegen.llvm_coerce;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.fn_values;
import spp.analyse.utils.marker_sups;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.function_prototype_ast;
import spp.asts.type_ast;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_size;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_target;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.utils.ice;
import spp.utils.types;
import genex;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);

namespace spp::codegen {
  /**
   * Rebuild a value as the same class at a different instantiation, attribute by attribute, widening each one whose
   * type changed. This is what a value written as a single alternative of a variant-typed generic argument needs:
   * "Pass(val=Some(..))" lowers as a "Pass[Some[T]]" where a "Pass[Opt[T]]" is wanted, and the two differ in the tag
   * and payload of that one attribute rather than in how their bytes are arranged.
   * @param llvm_val The value being converted, lowered as its own type.
   * @param target_type The instantiation being converted to.
   * @param source_type The type of @p llvm_val .
   * @param sm The scope manager, standing in the scope both types are resolved against.
   * @param name The name to give the generated value in the ir.
   * @param ctx The LLVM context containing all codegen info.
   * @return The rebuilt value, or @c nullptr when the two do not line up attribute for attribute.
   */
  static auto CoerceStructurally(
    llvm::Value *llvm_val,
    analyse::scopes::TypeRef const &target,
    analyse::scopes::TypeRef const &source,
    analyse::scopes::ScopeManager const &sm,
    Str const &name,
    LlvmCtx *ctx)
    -> llvm::Value*;

  /// A pointer to a "concrete" value placed into a pointer to a "dyn
  /// w" ("&Label" into "&dyn Widget", "NonNull[Label]" into
  /// "NonNull[dyn Widget]"): the address beside the type's vtable.
  static auto CoerceToDyn(
    llvm::Value *llvm_val, TypeRef const &concrete, TypeRef const &w,
    ScopeManager const &sm, Str const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// "llvm_val", an array of "source_elem"s, as an array of "target_elem"s: stored into a slot, each element loaded,
  /// coerced and stored into another in a loop, which is loaded back.
  static auto CoerceArrayInMemory(
    llvm::Value *llvm_val, llvm::ArrayType *source_type, llvm::ArrayType *target_type, TypeRef const &target_elem,
    TypeRef const &source_elem, ScopeManager const &sm, Str const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// A constant laid out byte for byte as "type", from constants
  /// at byte offsets in it: a packed struct of them, with zero
  /// bytes between and after. A constant aggregate is built so
  /// when one of its parts is not of its slot's own type: a
  /// variant's payload holding a member, which LLVM cannot read
  /// as the payload's integers once the member holds a pointer.
  static auto PackedConstant(
    llvm::Type *type, Vec<Pair<std::uint64_t, llvm::Constant*>> const &parts, LlvmCtx *ctx) -> llvm::Constant*;

  /// The byte offset of field "index" of the struct "type".
  static auto FieldOffset(llvm::Type *type, const unsigned index, LlvmCtx *ctx) -> std::uint64_t;

  /// A value naming a function that is going into a function
  /// type is replaced by the pair for the overload analysis
  /// chose there.
  static auto CoerceToFnValue(
    llvm::Value *llvm_val, TypeRef const &target,
    TypeRef const &source, ScopeManager const &sm,
    LlvmCtx const *ctx) -> llvm::Value*;

  /// A member placed into a variant ("S32" into "S32 or Str"),
  /// or a variant into a wider one ("S32 or Str" into "S32 or Str
  /// or Bool", a guaranteed subset).
  static auto CoerceToVariant(
    llvm::Value *llvm_val,
    analyse::scopes::TypeRef const &target,
    analyse::scopes::TypeRef const &source,
    analyse::scopes::ScopeManager const &sm,
    Str const &name,
    LlvmCtx *ctx)
    -> llvm::Value*;
}

auto spp::codegen::CoerceStructurally(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  Str const &name,
  LlvmCtx *ctx)
  -> llvm::Value* {
  //
  using analyse::scopes::TypeRef;
  using analyse::utils::type_compare::TypeEq;
  using analyse::utils::type_members::GetAllAttrs;
  auto const &scope = *sm.CurrentScope;

  // The two are the same class at different instantiations, so they have the same attributes in the same
  // declaration order and differ only where a generic argument does. Each attribute is carried over one at a time,
  // widening the ones whose type changed; a plain bitwise copy would leave an alternative's bytes where a
  // variant's tag and payload belong. Nothing is assumed about the physical order - each side maps its own
  // declaration index through its own field index map.

  // Get the source and target type symbols. These are
  // used to get the llvm type information from.
  const auto target_sym = target.Symbol;
  const auto source_sym = source.Symbol;
  if (target_sym == nullptr or source_sym == nullptr) {
    Ice("structural coercion between types with no type symbol");
  }

  // Extract the llvm type information needed for the
  // field mapping / rebuilding.
  const auto target_llvm_type = llvm::dyn_cast_or_null<llvm::StructType>(target_sym->LlvmInfo->LlvmType);
  const auto source_llvm_type = llvm::dyn_cast_or_null<llvm::StructType>(source_sym->LlvmInfo->LlvmType);
  if (target_llvm_type == nullptr or source_llvm_type == nullptr) { return nullptr; }

  // Get the attributes from the source and target
  // types.
  const auto target_attrs = GetAllAttrs(*target_sym);
  const auto source_attrs = GetAllAttrs(*source_sym);
  if (target_attrs.empty() or target_attrs.size() != source_attrs.size()) { return nullptr; }

  // A class whose lowered struct carries more than
  // its own attributes (the fat-pointer fields a
  // "Gen"/"Fun" superimposition prepends) shifts every
  // declared index by an amount this does not track,
  // so leave it alone.
  if (target_llvm_type->getNumElements() != target_attrs.size()
    or source_llvm_type->getNumElements() != source_attrs.size()) { return nullptr; }

  const auto source_slot = LlvmEntrySpill(llvm_val, name + ".widen.from", ctx);
  const auto target_slot = LlvmEntrySpill(llvm::Constant::getNullValue(target_llvm_type), name + ".widen.to", ctx);

  for (auto i = 0uz; i < target_attrs.size(); ++i) {
    const auto target_index = GetPhysicalFieldIndex(*target_sym->LlvmInfo, i);
    const auto source_index = GetPhysicalFieldIndex(*source_sym->LlvmInfo, i);
    const auto field_uid = name + ".widen." + std::to_string(i);

    // The attribute's own type, resolved from the scope the
    // two are being compared in.
    const auto target_attr_type = spp::get<1>(target_attrs[i]);
    const auto source_attr_type = spp::get<1>(source_attrs[i]);

    auto *field_val = static_cast<llvm::Value*>(ctx->Builder.CreateLoad(
      source_llvm_type->getElementType(source_index),
      ctx->Builder.CreateStructGEP(source_llvm_type, source_slot, source_index, field_uid + ".from.ptr"),
      field_uid + ".from"));

    if (not TypeEq(target_attr_type, source_attr_type, scope, scope)) {
      field_val = CoerceToSlot(field_val, target_attr_type, source_attr_type, sm, field_uid, ctx);
    }

    if (field_val == nullptr or field_val->getType() != target_llvm_type->getElementType(target_index)) {
      return nullptr;
    }
    ctx->Builder.CreateStore(
      field_val, ctx->Builder.CreateStructGEP(target_llvm_type, target_slot, target_index, field_uid + ".to.ptr"));
  }

  return ctx->Builder.CreateLoad(target_llvm_type, target_slot, name + ".widen");
}

auto spp::codegen::CoerceArrayInMemory(
  llvm::Value *llvm_val, llvm::ArrayType *source_type, llvm::ArrayType *target_type, TypeRef const &target_elem,
  TypeRef const &source_elem, ScopeManager const &sm, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  const auto from = LlvmEntrySpill(llvm_val, name + ".from", ctx);
  const auto into = LlvmEntryAlloca(target_type, name + ".into", ctx);

  // One element per pass: the index runs from 0 up to the length.
  const auto i64 = llvm::Type::getInt64Ty(*ctx->Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  const auto llvm_fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto before = ctx->Builder.GetInsertBlock();
  const auto loop_bb = llvm::BasicBlock::Create(*ctx->Context, name + ".loop", llvm_fn);
  const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, name + ".done", llvm_fn);
  ctx->Builder.CreateBr(loop_bb);
  ctx->Builder.SetInsertPoint(loop_bb);
  const auto index = ctx->Builder.CreatePHI(i64, 2, name + ".index");
  index->addIncoming(i0, before);
  const auto elem = ctx->Builder.CreateLoad(
    source_type->getElementType(), ctx->Builder.CreateInBoundsGEP(source_type, from, {i0, index}), name + ".elem");
  const auto coerced = CoerceToSlot(elem, target_elem, source_elem, sm, name + ".elem", ctx);
  ctx->Builder.CreateStore(coerced, ctx->Builder.CreateInBoundsGEP(target_type, into, {i0, index}));

  // The element's coercion may have left the loop's block ("CoerceToVariant" through memory), so the back edge is
  // from wherever it ended.
  const auto next = ctx->Builder.CreateAdd(index, llvm::ConstantInt::get(i64, 1), name + ".next", true, true);
  index->addIncoming(next, ctx->Builder.GetInsertBlock());
  ctx->Builder.CreateCondBr(
    ctx->Builder.CreateICmpULT(next, llvm::ConstantInt::get(i64, target_type->getNumElements())), loop_bb, done_bb);
  ctx->Builder.SetInsertPoint(done_bb);
  return ctx->Builder.CreateLoad(target_type, into, name + ".result");
}

auto spp::codegen::PackedConstant(
  llvm::Type *type, Vec<Pair<std::uint64_t, llvm::Constant*>> const &parts, LlvmCtx *ctx) -> llvm::Constant* {
  auto const &dl = ctx->Module->getDataLayout();
  auto fields = Vec<llvm::Constant*>();
  auto at = std::uint64_t{0};
  const auto pad = [&](const std::uint64_t to) {
    if (to <= at) { return; }
    fields.emplace_back(llvm::Constant::getNullValue(llvm::ArrayType::get(ctx->Builder.getInt8Ty(), to - at)));
  };
  for (auto const &[offset, part] : parts) {
    pad(offset);
    fields.emplace_back(part);
    at = offset + dl.getTypeAllocSize(part->getType()).getFixedValue();
  }
  pad(dl.getTypeAllocSize(type).getFixedValue());
  return llvm::ConstantStruct::getAnon(*ctx->Context, fields, true);
}

auto spp::codegen::FieldOffset(llvm::Type *type, const unsigned index, LlvmCtx *ctx) -> std::uint64_t {
  const auto i32 = ctx->Builder.getInt32Ty();
  llvm::Value *const indices[] = {llvm::ConstantInt::get(i32, 0), llvm::ConstantInt::get(i32, index)};
  return static_cast<std::uint64_t>(ctx->Module->getDataLayout().getIndexedOffsetInType(type, indices));
}

auto spp::codegen::CoerceToFnValue(
  llvm::Value *llvm_val, TypeRef const &target,
  TypeRef const &source, ScopeManager const &sm,
  LlvmCtx const *ctx) -> llvm::Value* {
  // A named function carries nothing at runtime, so whatever was
  // loaded for it is dropped and the chosen overload built. One
  // with no overload to build is an error here: passing on the
  // loaded mock would call a null function.
  namespace fv = analyse::utils::fn_values;
  if (llvm_val == nullptr or not fv::NamesFnInto(source, target, *sm.CurrentScope)) { return llvm_val; }
  const auto fn = fv::FindFnValue(source, target, sm);
  const auto into = " into " + target.Symbol->FqName()->ToString();
  if (fn == nullptr) { Ice("no overload of a function value was found for its function type" + into); }
  if (fn->GetLlvmFn() == nullptr or fn->GetLlvmFn()->Target == nullptr) {
    Ice("the overload of a function value has no llvm function: " + fn->PrintSignature("") + into);
  }
  const auto fn_sup = analyse::utils::marker_sups::FindFnSup(*target.Symbol->FqName(), *sm.CurrentScope);
  return BuildFnValue(*fn->GetLlvmFn()->Target, fn_sup, ctx);
}

auto spp::codegen::CoerceToVariant(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  Str const &name,
  LlvmCtx *ctx)
  -> llvm::Value* {
  //
  using analyse::scopes::TypeRef;
  using analyse::utils::type_compare::TypeEq;
  using analyse::utils::type_members::VariantMemberRefs;
  using analyse::utils::type_predicates::IsTypeVariant;
  auto const &scope = *sm.CurrentScope;

  if (llvm_val == nullptr or target.Symbol == nullptr or source.Symbol == nullptr) { return llvm_val; }

  // Only a variant target ever needs a coercion, and a value
  // already of the target type is one.
  if (not IsTypeVariant(target, scope)) { return llvm_val; }
  if (TypeEq(target, source, scope, scope)) { return llvm_val; }

  // Asked for rather than read, as a type is only lowered when
  // something first needs it.
  const auto target_llvm_type = GetLlvmTypeOf(target.WithoutConvention(), ctx);
  SPP_ASSERT(target_llvm_type != nullptr);

  // A member value (source) is wrapped: tagged and copied into
  // the payload.
  if (not IsTypeVariant(source, scope)) {
    const auto tag = GetVariantIndexOfMember(target, source, scope);
    if (not tag.has_value()) { return llvm_val; }

    // A constant ("cmp x: Opt[S32] = Some(val=1)") cannot be
    // tagged and copied through a stack slot, so it is built in
    // place: the tag, then the member where the payload starts.
    if (const auto member_const = llvm::dyn_cast<llvm::Constant>(llvm_val);
      ctx->InConstantContext and member_const != nullptr) {
      auto parts = Vec<Pair<std::uint64_t, llvm::Constant*>>{
        {0, llvm::ConstantInt::get(GetVariantTagType(ctx), *tag)}};
      if (not IsValuelessType(member_const->getType())) {
        parts.emplace_back(FieldOffset(target_llvm_type, 1, ctx), member_const);
      }
      return PackedConstant(target_llvm_type, parts, ctx);
    }

    // The alternative is matched with the variant rule turned off, but only at the top level - the comparison of
    // the generic arguments below it turns it back on, so a "Pass[Opt[T]]" answers to a "Pass[Some[T]]". That is
    // wanted, it is how a value written as one alternative is accepted at all, but it means the source is not
    // necessarily laid out as the alternative it matched: copying it into the payload as-is leaves the narrower
    // thing's bytes where the alternative's belong, and the variant reads back as neither. The lowered types say
    // whether that happened.
    auto *member_val = llvm_val;
    const auto members = VariantMemberRefs(target, scope);
    // Compared as the member is lowered, its borrow included: a borrowed member ("&T or None") is a pointer, never
    // its symbol's own struct, so a borrow placed into one is no narrower thing to rebuild.
    if (const auto member_sym = *tag < members.size() ? members[*tag].Symbol : nullptr;
      member_sym != nullptr and GetLlvmTypeOf(members[*tag], ctx) != llvm_val->getType()) {
      if (const auto rebuilt = CoerceStructurally(
        llvm_val, members[*tag], source, sm, name, ctx); rebuilt != nullptr) {
        member_val = rebuilt;
      }
    }
    return BuildVariant(member_val, target_llvm_type, *tag, name, ctx);
  }

  // Otherwise, one variant widened into another ("Str or Bool"
  // into "Str or Bool or S32"), through memory as the payload is
  // copied; left as it is if it is not one.
  const auto source_slot = LlvmEntrySpill(llvm_val, name + ".from.slot", ctx);
  const auto widened = WidenVariant(source_slot, source, target, scope, name, ctx);
  return widened != nullptr ? ctx->Builder.CreateLoad(target_llvm_type, widened, name) : llvm_val;
}

auto spp::codegen::BuildAggregate(
  llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> const &elems, Str const &name, LlvmCtx *ctx)
  -> llvm::Value* {
  const auto slot_type = [type](const unsigned index) {
    return type->isArrayTy() ? type->getArrayElementType() : type->getStructElementType(index);
  };
  const auto reshaped = genex::any_of(
    elems, [&](auto const &e) { return e.second->getType() != slot_type(e.first); });
  // Every element a constant of its slot's type: one constant, a slot not given poison. Folding an "insertvalue" chain
  // instead makes a whole new constant per element, kept, which is quadratic (8000 elements: 2 GB).
  const auto all_constant = genex::all_of(elems, [](auto const &e) { return llvm::isa<llvm::Constant>(e.second); });
  if (not reshaped and all_constant) {
    const auto count = type->isArrayTy() ? type->getArrayNumElements() : type->getStructNumElements();
    auto slots = Vec<llvm::Constant*>(count, nullptr);
    for (auto i = 0u; i < count; ++i) { slots[i] = llvm::PoisonValue::get(slot_type(i)); }
    for (auto const &[index, elem] : elems) { slots[index] = llvm::cast<llvm::Constant>(elem); }
    if (type->isArrayTy()) { return llvm::ConstantArray::get(llvm::cast<llvm::ArrayType>(type), slots); }
    return llvm::ConstantStruct::get(llvm::cast<llvm::StructType>(type), slots);
  }
  if (not reshaped) {
    auto out = static_cast<llvm::Value*>(llvm::PoisonValue::get(type));
    for (auto const &[index, elem] : elems) { out = ctx->Builder.CreateInsertValue(out, elem, {index}, name); }
    return out;
  }
  auto const &dl = ctx->Module->getDataLayout();
  auto parts = Vec<Pair<std::uint64_t, llvm::Constant*>>();
  for (auto const &[index, elem] : elems) {
    const auto elem_const = llvm::dyn_cast<llvm::Constant>(elem);
    if (elem_const == nullptr) { Ice("an element of another shape than its slot's outside a constant"); }
    const auto offset = type->isArrayTy()
      ? index * dl.getTypeAllocSize(type->getArrayElementType()).getFixedValue()
      : FieldOffset(type, index, ctx);
    parts.emplace_back(offset, elem_const);
  }
  genex::actions::sort(parts, {}, [](auto const &p) { return p.first; });
  return PackedConstant(type, parts, ctx);
}

auto spp::codegen::BuildAggregateInMemory(
  llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> elems, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  const auto count = type->isArrayTy() ? type->getArrayNumElements() : type->getStructNumElements();
  const auto slot_type = [type](const unsigned index) {
    return type->isArrayTy() ? type->getArrayElementType() : type->getStructElementType(index);
  };

  // A constant context's aggregate is one constant, every slot given a value (a synthesized fat-pointer field, say).
  if (ctx->InConstantContext) {
    auto filled = Vec<bool>(count, false);
    for (auto const &[index, elem] : elems) {
      SPP_ASSERT(llvm::isa<llvm::Constant>(elem));
      filled[index] = true;
    }
    for (auto i = 0u; i < count; ++i) {
      if (not filled[i]) { elems.emplace_back(i, llvm::Constant::getNullValue(slot_type(i))); }
    }
    return BuildAggregate(type, elems, name, ctx);
  }

  // Every slot a constant of its own type: one constant, with no stack slot, per-element GEP and store, or load.
  const auto all_constant = elems.size() == count and genex::all_of(elems, [&](auto const &e) {
    return llvm::isa<llvm::Constant>(e.second) and e.second->getType() == slot_type(e.first);
  });
  if (all_constant) { return BuildAggregate(type, elems, name, ctx); }

  const auto slot = LlvmEntryAlloca(type, name + ".slot", ctx);
  for (auto const &[index, elem] : elems) {
    const auto elem_ptr = type->isArrayTy()
      ? ctx->Builder.CreateConstInBoundsGEP2_64(type, slot, 0, index, name + ".elem")
      : ctx->Builder.CreateStructGEP(type, slot, index, name + ".elem");
    ctx->Builder.CreateStore(elem, elem_ptr);
  }
  return ctx->Builder.CreateLoad(type, slot, name);
}

auto spp::codegen::DynVtableFor(
  TypeRef const &concrete, TypeRef const &w, ScopeManager const &sm, LlvmCtx *ctx) -> llvm::Constant* {
  auto const &concrete_sym = *concrete.Symbol->AsBound();
  auto const &w_sym = *w.Symbol->AsBound();
  const auto concrete_name = mangle::MangleTypeName(concrete_sym);
  const auto name = "vtable." + concrete_name + ".dyn." + mangle::MangleTypeName(w_sym);
  if (const auto existing = ctx->Module->getNamedGlobal(name); existing != nullptr) { return existing; }

  auto const *const slots = analyse::utils::dyn_dispatch::VtableSlots(concrete, w);
  if (slots == nullptr) { Ice("no vtable was required for " + concrete_name + " as dyn " + mangle::MangleTypeName(w_sym)); }

  // The header: the helper destroying a value of the concrete type in place, declared here and given its body once
  // the module's own code is ("EmitDynDropThunks"), then the concrete type's size and alignment. The vtable's own
  // address is what identifies the type ("is_exactly").
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto drop_name = "dyn.drop." + concrete_name;
  auto drop_fn = ctx->Module->getFunction(drop_name);
  if (drop_fn == nullptr) {
    drop_fn = llvm::Function::Create(
      DropFnType(ctx), llvm::GlobalValue::LinkOnceODRLinkage, drop_name, ctx->Module.get());
    drop_fn->setVisibility(llvm::GlobalValue::HiddenVisibility);
    drop_fn->addFnAttr(llvm::Attribute::NoUnwind);
    StampCfiDynSlot(*drop_fn, kDynDropSignature);
    ctx->DynDropThunks.emplace_back(analyse::scopes::BareOf(concrete.Id), drop_fn);
  }
  // The header, at "dyn_dispatch::kVtableDropSlot", "kVtableSizeSlot" and "kVtableAlignSlot".
  auto fields = Vec<llvm::Constant*>{
    drop_fn,
    llvm::ConstantInt::get(size_ty, SizeOf(sm, concrete)),
    llvm::ConstantInt::get(size_ty, AlignOf(sm, concrete))};

  // Each slot's copy, declared here if it is defined in another module; null for a slot the type has no copy of.
  for (auto *const slot : *slots) {
    const auto fn = slot != nullptr ? slot->GetLlvmFn() : nullptr;
    if (fn == nullptr or fn->Target == nullptr) {
      fields.push_back(llvm::ConstantPointerNull::get(ptr_ty));
      continue;
    }
    StampCfiDynSlot(*fn->Target, analyse::utils::dyn_dispatch::SlotSignature(*slot));
    fields.push_back(GetOrAddTargetIntoCurrentModule(*fn->Target, *ctx->Module));
  }

  // After the methods, the same type's vtable for each supertype "w" is upcast to ("dyn_dispatch::UpcastsOf").
  for (auto const &s : analyse::utils::dyn_dispatch::UpcastsOf(w)) { fields.push_back(DynVtableFor(concrete, s, sm, ctx)); }

  auto field_types = Vec<llvm::Type*>();
  for (auto const *const field : fields) { field_types.push_back(field->getType()); }
  const auto vtable_ty = llvm::StructType::get(*ctx->Context, field_types);
  const auto vtable = new llvm::GlobalVariable(
    *ctx->Module, vtable_ty, true, llvm::GlobalValue::LinkOnceODRLinkage,
    llvm::ConstantStruct::get(vtable_ty, fields), name);
  vtable->setVisibility(llvm::GlobalValue::HiddenVisibility);
  return vtable;
}

auto spp::codegen::CoerceToDyn(
  llvm::Value *llvm_val, TypeRef const &concrete, TypeRef const &w,
  ScopeManager const &sm, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  const auto vtable = DynVtableFor(concrete, w, sm, ctx);
  auto pair = static_cast<llvm::Value*>(llvm::PoisonValue::get(FatPtrType(ctx)));
  pair = ctx->Builder.CreateInsertValue(pair, llvm_val, {0}, name + ".dyn.data");
  return ctx->Builder.CreateInsertValue(pair, vtable, {1}, name + ".dyn");
}

auto spp::codegen::CoerceToSlot(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  Str const &name,
  LlvmCtx *ctx)
  -> llvm::Value* {
  //
  using analyse::utils::type_predicates::IsTypeArray;
  using analyse::utils::type_predicates::IsTypeTuple;
  auto const &scope = *sm.CurrentScope;

  // A "!" value never exists, so whatever consumes it is dead
  // code - but it still has to be valid IR, so it stands in as
  // poison of the type the consumer expects.
  if (llvm_val != nullptr and source.IsNever and not target.IsNever) {
    if (const auto target_llvm_type = GetLlvmTypeOf(target, ctx);
      not IsValuelessType(target_llvm_type)) {
      return llvm::PoisonValue::get(target_llvm_type);
    }
  }
  if (llvm_val == nullptr or target.Symbol == nullptr or source.Symbol == nullptr) { return llvm_val; }

  // An upcast ("&dyn Label" into "&dyn Widget"): the same address, beside the vtable the value's own one holds for the
  // supertype. A smart pointer is rebuilt attribute by attribute, which reaches its "NonNull".
  if (const auto upcast = analyse::utils::dyn_dispatch::DynUpcast(source, target, scope); upcast.has_value()) {
    if (source.IsBorrowed() or analyse::utils::type_predicates::IsTypePointer(source, scope)) {
      const auto index = analyse::utils::dyn_dispatch::UpcastSlotIndex(upcast->first, upcast->second);
      if (not index.has_value()) { Ice("an upcast was not analysed"); }
      const auto vtable = LoadVtableSlot(
        llvm_val, *index, llvm::PointerType::get(*ctx->Context, 0), name + ".upcast.vtable", ctx);
      return ctx->Builder.CreateInsertValue(llvm_val, vtable, {1}, name + ".upcast");
    }
    if (const auto rebuilt = CoerceStructurally(llvm_val, target, source, sm, name, ctx); rebuilt != nullptr) {
      return rebuilt;
    }
    Ice("a smart pointer could not be rebuilt as one pointing at another dyn type");
  }

  // Into a pointer to a "dyn" type: a borrow ("&Label" into "&dyn Widget") or a "NonNull" is the address beside the
  // value's type's vtable; any other smart pointer is rebuilt attribute by attribute, which reaches its "NonNull".
  // "dyn" to "dyn" is a cast.
  if (const auto coercion = analyse::utils::dyn_dispatch::DynCoercion(source, target, scope); coercion.has_value()) {
    if (source.IsBorrowed() or analyse::utils::type_predicates::IsTypePointer(source, scope)) {
      return CoerceToDyn(llvm_val, coercion->first, coercion->second, sm, name, ctx);
    }
    if (const auto rebuilt = CoerceStructurally(llvm_val, target, source, sm, name, ctx); rebuilt != nullptr) {
      return rebuilt;
    }
    Ice("a smart pointer could not be rebuilt as one pointing at a dyn type");
  }

  // A tuple or an array is coerced element by element when the two types differ: "(Some[T], U64)" into "(Opt[T],
  // U64)" differs only in the variant inside it, and "($f, U64)" into "(FunRef[..], U64)" only in the function value.
  // The second pair lower alike, as a function's mock and its value are both "{ fn_ptr, env_ptr }", so they are told
  // apart by identity as well. Not by "TypeEq": its comparison of the generic arguments lets a variant take one of
  // its members.
  const auto target_llvm_type = GetLlvmTypeOf(target, ctx);
  const auto source_llvm_type = GetLlvmTypeOf(source, ctx);
  const auto differ = target_llvm_type != nullptr and source_llvm_type != nullptr
    and (target_llvm_type != source_llvm_type or target.Id != source.Id);

  // A tuple has no attributes for "CoerceStructurally" to walk, and its layout leaves out its valueless elements, so
  // each side maps a declared index through its own field index map, and a valueless element has nothing to carry.
  if (differ and IsTypeTuple(target, scope) and IsTypeTuple(source, scope)) {
    const auto target_args = target.Symbol->TypeArgRefs();
    const auto source_args = source.Symbol->TypeArgRefs();
    if (target_args.size() == source_args.size()) {
      // A large one is coerced through memory, as a large array is: built as a value ("insertvalue"), it could not be
      // emitted ("LowerLargeAggregates").
      const auto in_memory = not llvm::isa<llvm::Constant>(llvm_val)
        and IsLargeAggregate(target_llvm_type, ctx->Module.get());
      const auto from = in_memory ? LlvmEntrySpill(llvm_val, name + ".tup.from", ctx) : nullptr;
      const auto into = in_memory ? LlvmEntryAlloca(target_llvm_type, name + ".tup.into", ctx) : nullptr;

      auto elems = Vec<Pair<unsigned, llvm::Value*>>();
      for (auto i = 0uz; i < target_args.size(); ++i) {
        if (IsValuelessType(GetLlvmTypeOf(target_args[i], ctx))) { continue; }
        const auto elem_name = name + ".tup." + std::to_string(i);
        const auto from_index = GetPhysicalFieldIndex(*source.Symbol->LlvmInfo, i);
        const auto into_index = GetPhysicalFieldIndex(*target.Symbol->LlvmInfo, i);
        auto elem = in_memory
          ? ctx->Builder.CreateLoad(
            source_llvm_type->getStructElementType(from_index),
            ctx->Builder.CreateStructGEP(source_llvm_type, from, from_index), elem_name + ".from")
          : ctx->Builder.CreateExtractValue(llvm_val, {from_index}, elem_name + ".from");
        elem = CoerceToSlot(elem, target_args[i], source_args[i], sm, elem_name, ctx);
        if (not in_memory) {
          elems.emplace_back(into_index, elem);
          continue;
        }
        ctx->Builder.CreateStore(elem, ctx->Builder.CreateStructGEP(target_llvm_type, into, into_index));
      }
      if (in_memory) { return ctx->Builder.CreateLoad(target_llvm_type, into, name + ".tup"); }
      return BuildAggregate(target_llvm_type, elems, name + ".tup", ctx);
    }
  }

  // An array keeps its elements in order, all of the one type "T".
  if (differ and IsTypeArray(target, scope) and IsTypeArray(source, scope)) {
    const auto target_arr_type = llvm::dyn_cast<llvm::ArrayType>(target_llvm_type);
    const auto source_arr_type = llvm::dyn_cast<llvm::ArrayType>(source_llvm_type);
    if (target_arr_type != nullptr and source_arr_type != nullptr
      and target_arr_type->getNumElements() == source_arr_type->getNumElements()) {
      const auto target_elem = target.Symbol->TypeArgRef("T");
      const auto source_elem = source.Symbol->TypeArgRef("T");

      // A large one is coerced through memory, an element per pass of a loop: built as a value ("insertvalue"), it
      // could not be emitted ("LowerLargeAggregates"), and its elements would be unrolled.
      if (not llvm::isa<llvm::Constant>(llvm_val) and IsLargeAggregate(target_arr_type, ctx->Module.get())) {
        return CoerceArrayInMemory(
          llvm_val, source_arr_type, target_arr_type, target_elem, source_elem, sm, name + ".arr", ctx);
      }
      auto elems = Vec<Pair<unsigned, llvm::Value*>>();
      for (auto i = 0u; i < static_cast<unsigned>(target_arr_type->getNumElements()); ++i) {
        const auto elem_name = name + ".arr." + std::to_string(i);
        const auto elem = ctx->Builder.CreateExtractValue(llvm_val, {i}, elem_name + ".from");
        elems.emplace_back(i, CoerceToSlot(elem, target_elem, source_elem, sm, elem_name, ctx));
      }
      return BuildAggregate(target_llvm_type, elems, name + ".arr", ctx);
    }
  }

  // Otherwise the value itself is the function value or the
  // variant member, if it is either.
  llvm_val = CoerceToFnValue(llvm_val, target, source, sm, ctx);
  return CoerceToVariant(llvm_val, target, source, sm, name, ctx);
}
