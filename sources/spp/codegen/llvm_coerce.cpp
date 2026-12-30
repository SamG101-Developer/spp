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
import spp.codegen.llvm_aggregate;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_dyn;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_sym_info;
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
  namespace {
    /// One element of an aggregate coerced into another's: read at the source's physical index "From", coerced from
    /// "Source" to "Target", put at the target's "Into".
    struct ElemCoercion {
      unsigned From;
      unsigned Into;
      analyse::scopes::TypeRef Target;
      analyse::scopes::TypeRef Source;
    };
  }

  /// The aggregate "llvm_val" (of "source_type") rebuilt as "target_type" element by element ("ElemCoercion"), each
  /// through "CoerceToSlot": a tuple's, an array's, or a class's attributes. "in_memory" reads and builds through
  /// stack slots (a class always, an aggregate of 1 KiB or more, which cannot be a value: "LowerLargeAggregates");
  /// then null when an element does not come out as its slot's type. Otherwise by value ("BuildAggregate").
  static auto CoerceElements(
    llvm::Value *llvm_val, llvm::Type *source_type, llvm::Type *target_type, Vec<ElemCoercion> const &elems,
    bool in_memory, ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value*;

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
    llvm::Twine const &name,
    LlvmCtx &ctx)
    -> llvm::Value*;

  /// A pointer to a "concrete" value placed into a pointer to a "dyn
  /// w" ("&Label" into "&dyn Widget", "NonNull[Label]" into
  /// "NonNull[dyn Widget]"): the address beside the type's vtable.
  static auto CoerceToDyn(
    llvm::Value *llvm_val, TypeRef const &concrete, TypeRef const &w,
    ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value*;

  /// "llvm_val", an array of "source_elem"s, as an array of "target_elem"s: stored into a slot, each element loaded,
  /// coerced and stored into another in a loop, which is loaded back.
  static auto CoerceArrayInMemory(
    llvm::Value *llvm_val, llvm::ArrayType *source_type, llvm::ArrayType *target_type, TypeRef const &target_elem,
    TypeRef const &source_elem, ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value*;

  /// A value naming a function that is going into a function
  /// type is replaced by the pair for the overload analysis
  /// chose there.
  static auto CoerceToFnValue(
    llvm::Value *llvm_val, TypeRef const &target,
    TypeRef const &source, ScopeManager const &sm,
    LlvmCtx &ctx) -> llvm::Value*;

  /// A member placed into a variant ("S32" into "S32 or Str"),
  /// or a variant into a wider one ("S32 or Str" into "S32 or Str
  /// or Bool", a guaranteed subset).
  static auto CoerceToVariant(
    llvm::Value *llvm_val,
    analyse::scopes::TypeRef const &target,
    analyse::scopes::TypeRef const &source,
    analyse::scopes::ScopeManager const &sm,
    llvm::Twine const &name,
    LlvmCtx &ctx)
    -> llvm::Value*;
}

auto spp::codegen::CoerceStructurally(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  llvm::Twine const &name,
  LlvmCtx &ctx)
  -> llvm::Value* {
  //
  using analyse::scopes::TypeRef;
  using analyse::utils::type_members::GetAllAttrs;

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
  const auto target_llvm_type = llvm::dyn_cast_or_null<llvm::StructType>(GetLlvmTypeOf(target.WithoutConvention(), ctx));
  const auto source_llvm_type = llvm::dyn_cast_or_null<llvm::StructType>(GetLlvmTypeOf(source.WithoutConvention(), ctx));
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

  auto const &from = LayoutOf(source, ctx);
  auto const &into = LayoutOf(target, ctx);
  auto elems = Vec<ElemCoercion>();
  for (auto i = 0uz; i < target_attrs.size(); ++i) {
    elems.emplace_back(ElemCoercion{
      .From = from.FieldIndex(i), .Into = into.FieldIndex(i),
      .Target = spp::get<1>(target_attrs[i]), .Source = spp::get<1>(source_attrs[i])});
  }
  return CoerceElements(llvm_val, source_llvm_type, target_llvm_type, elems, true, sm, name + ".widen", ctx);
}

auto spp::codegen::CoerceElements(
  llvm::Value *llvm_val, llvm::Type *source_type, llvm::Type *target_type, Vec<ElemCoercion> const &elems,
  const bool in_memory, ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  const auto slot_type = [](llvm::Type *type, const unsigned index) {
    return type->isArrayTy() ? type->getArrayElementType() : type->getStructElementType(index);
  };
  const auto from = in_memory ? LlvmEntrySpill(llvm_val, name + ".from", ctx) : nullptr;
  auto built = Vec<Pair<unsigned, llvm::Value*>>();
  built.reserve(elems.size());
  for (auto const &elem : elems) {
    const auto elem_name = (name + "." + std::to_string(elem.Into)).str();
    auto val = in_memory
      ? static_cast<llvm::Value*>(ctx.Builder.CreateLoad(
        slot_type(source_type, elem.From),
        source_type->isArrayTy()
          ? ctx.Builder.CreateConstInBoundsGEP2_64(source_type, from, 0, elem.From, elem_name + ".from.ptr")
          : ctx.Builder.CreateStructGEP(source_type, from, elem.From, elem_name + ".from.ptr"), elem_name + ".from"))
      : ctx.Builder.CreateExtractValue(llvm_val, {elem.From}, elem_name + ".from");
    val = CoerceToSlot(val, elem.Target, elem.Source, sm, elem_name, ctx);
    if (val == nullptr or (in_memory and val->getType() != slot_type(target_type, elem.Into))) { return nullptr; }
    built.emplace_back(elem.Into, val);
  }
  return in_memory
    ? BuildAggregateInMemory(target_type, std::move(built), name, ctx)
    : BuildAggregate(target_type, built, name, ctx);
}

auto spp::codegen::CoerceArrayInMemory(
  llvm::Value *llvm_val, llvm::ArrayType *source_type, llvm::ArrayType *target_type, TypeRef const &target_elem,
  TypeRef const &source_elem, ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  const auto from = LlvmEntrySpill(llvm_val, name + ".from", ctx);
  const auto into = LlvmEntryAlloca(target_type, name + ".into", ctx);

  // One element per pass: the index runs from 0 up to the length.
  const auto i64 = llvm::Type::getInt64Ty(*ctx.Context);
  const auto i0 = llvm::ConstantInt::get(i64, 0);
  const auto llvm_fn = ctx.Builder.GetInsertBlock()->getParent();
  const auto before = ctx.Builder.GetInsertBlock();
  const auto loop_bb = llvm::BasicBlock::Create(*ctx.Context, name + ".loop", llvm_fn);
  const auto done_bb = llvm::BasicBlock::Create(*ctx.Context, name + ".done", llvm_fn);
  ctx.Builder.CreateBr(loop_bb);
  ctx.Builder.SetInsertPoint(loop_bb);
  const auto index = ctx.Builder.CreatePHI(i64, 2, name + ".index");
  index->addIncoming(i0, before);
  const auto elem = ctx.Builder.CreateLoad(
    source_type->getElementType(), ctx.Builder.CreateInBoundsGEP(source_type, from, {i0, index}, name + ".elem.ptr"),
    name + ".elem");
  const auto coerced = CoerceToSlot(elem, target_elem, source_elem, sm, name + ".elem", ctx);
  ctx.Builder.CreateStore(coerced, ctx.Builder.CreateInBoundsGEP(target_type, into, {i0, index}, name + ".into.ptr"));

  // The element's coercion may have left the loop's block ("CoerceToVariant" through memory), so the back edge is
  // from wherever it ended.
  const auto next = ctx.Builder.CreateAdd(index, llvm::ConstantInt::get(i64, 1), name + ".next", true, true);
  index->addIncoming(next, ctx.Builder.GetInsertBlock());
  ctx.Builder.CreateCondBr(
    ctx.Builder.CreateICmpULT(next, llvm::ConstantInt::get(i64, target_type->getNumElements()), name + ".more"),
    loop_bb, done_bb);
  ctx.Builder.SetInsertPoint(done_bb);
  return ctx.Builder.CreateLoad(target_type, into, name + ".result");
}

auto spp::codegen::CoerceToFnValue(
  llvm::Value *llvm_val, TypeRef const &target,
  TypeRef const &source, ScopeManager const &sm,
  LlvmCtx &ctx) -> llvm::Value* {
  // A named function carries nothing at runtime, so whatever was
  // loaded for it is dropped and the chosen overload built. One
  // with no overload to build is an error here: passing on the
  // loaded mock would call a null function.
  namespace fv = analyse::utils::fn_values;
  if (llvm_val == nullptr or not fv::NamesFnInto(source, target, *sm.CurrentScope)) { return llvm_val; }
  const auto fn = fv::FindFnValue(source, target, sm);
  if (fn == nullptr) {
    Ice("no overload of a function value was found for its function type into " + target.Symbol->FqName()->ToString());
  }
  const auto fn_sup = analyse::utils::marker_sups::FindFnSup(*target.Symbol->FqName(), *sm.CurrentScope);
  FnOf(*fn, sm, ctx);
  return BuildFnValue(*fn->GetLlvmFn(), fn_sup, ctx);
}

auto spp::codegen::CoerceToVariant(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  llvm::Twine const &name,
  LlvmCtx &ctx)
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
      ctx.InConstantContext and member_const != nullptr) {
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
  return widened != nullptr ? ctx.Builder.CreateLoad(target_llvm_type, widened, name) : llvm_val;
}

auto spp::codegen::CoerceToDyn(
  llvm::Value *llvm_val, TypeRef const &concrete, TypeRef const &w,
  ScopeManager const &sm, llvm::Twine const &name, LlvmCtx &ctx) -> llvm::Value* {
  const auto vtable = DynVtableFor(concrete, w, sm, ctx);
  auto pair = static_cast<llvm::Value*>(llvm::PoisonValue::get(FatPtrType(ctx)));
  pair = ctx.Builder.CreateInsertValue(pair, llvm_val, {0}, name + ".dyn.data");
  return ctx.Builder.CreateInsertValue(pair, vtable, {1}, name + ".dyn");
}

auto spp::codegen::CoerceToSlot(
  llvm::Value *llvm_val,
  analyse::scopes::TypeRef const &target,
  analyse::scopes::TypeRef const &source,
  analyse::scopes::ScopeManager const &sm,
  llvm::Twine const &name,
  LlvmCtx &ctx)
  -> llvm::Value* {
  //
  using analyse::utils::type_predicates::IsTypeArray;
  using analyse::utils::type_predicates::IsTypeTuple;
  auto const &scope = *sm.CurrentScope;

  // A "!" value never exists, so whatever consumes it is dead
  // code - but it still has to be valid IR, so it stands in as
  // poison of the type the consumer expects.
  if (llvm_val != nullptr and source.IsNever and not target.IsNever) {
    return llvm::PoisonValue::get(GetLlvmTypeOf(target, ctx));
  }
  if (llvm_val == nullptr or target.Symbol == nullptr or source.Symbol == nullptr) { return llvm_val; }

  // Into a pointer to a "dyn" type. A borrow or a "NonNull" is an address beside a vtable: into "&dyn Widget" from
  // "&Label", the value's type's vtable; from "&dyn Label" (an upcast), the vtable the value's own one holds for the
  // supertype, beside the same address. Any other smart pointer is rebuilt attribute by attribute, which reaches its
  // "NonNull". "dyn" to "dyn" otherwise is a cast.
  const auto upcast = analyse::utils::dyn_dispatch::DynUpcast(source, target, scope);
  const auto coercion = upcast.has_value()
    ? Opt<Pair<TypeRef, TypeRef>>() : analyse::utils::dyn_dispatch::DynCoercion(source, target, scope);
  if (upcast.has_value() or coercion.has_value()) {
    if (source.IsBorrowed() or analyse::utils::type_predicates::IsTypePointer(source, scope)) {
      if (coercion.has_value()) { return CoerceToDyn(llvm_val, coercion->first, coercion->second, sm, name, ctx); }
      const auto index = analyse::utils::dyn_dispatch::UpcastSlotIndex(upcast->first, upcast->second);
      if (not index.has_value()) { Ice("an upcast was not analysed"); }
      const auto vtable = LoadVtableSlot(llvm_val, *index, ctx.Builder.getPtrTy(), name + ".upcast.vtable", ctx);
      return ctx.Builder.CreateInsertValue(llvm_val, vtable, {1}, name + ".upcast");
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
        and IsLargeAggregate(target_llvm_type, ctx.Module.get());
      auto const &from = LayoutOf(source, ctx);
      auto const &into = LayoutOf(target, ctx);
      auto elems = Vec<ElemCoercion>();
      for (auto i = 0uz; i < target_args.size(); ++i) {
        elems.emplace_back(ElemCoercion{
          .From = from.FieldIndex(i), .Into = into.FieldIndex(i), .Target = target_args[i],
          .Source = source_args[i]});
      }
      if (const auto out = CoerceElements(
        llvm_val, source_llvm_type, target_llvm_type, elems, in_memory, sm, name + ".tup", ctx); out != nullptr) {
        return out;
      }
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
      if (not llvm::isa<llvm::Constant>(llvm_val) and IsLargeAggregate(target_arr_type, ctx.Module.get())) {
        return CoerceArrayInMemory(
          llvm_val, source_arr_type, target_arr_type, target_elem, source_elem, sm, name + ".arr", ctx);
      }
      auto elems = Vec<ElemCoercion>();
      for (auto i = 0u; i < static_cast<unsigned>(target_arr_type->getNumElements()); ++i) {
        elems.emplace_back(ElemCoercion{.From = i, .Into = i, .Target = target_elem, .Source = source_elem});
      }
      return CoerceElements(llvm_val, source_llvm_type, target_llvm_type, elems, false, sm, name + ".arr", ctx);
    }
  }

  // Otherwise the value itself is the function value or the
  // variant member, if it is either.
  llvm_val = CoerceToFnValue(llvm_val, target, source, sm, ctx);
  return CoerceToVariant(llvm_val, target, source, sm, name, ctx);
}
