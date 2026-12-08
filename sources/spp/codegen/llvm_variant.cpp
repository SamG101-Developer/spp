module;
#include <spp/macros.hpp>

module spp.codegen.llvm_variant;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_size;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_type;
import spp.utils.ice;
import spp.utils.types;
import spp.utils.uid;
import genex;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts, TypeAst);

namespace spp::codegen {
  /// Where a pattern narrowing a variant subject to "pattern_type" binds
  /// from: the subject's storage at "subject_ptr", of "subject_type" (read
  /// through first, for a borrow), stepped into payload by payload. Each
  /// level of the pattern selects a member of the subject it applies to,
  /// whose payload is the subject of the level below ("Some[Some[T]]" on
  /// "Opt[Opt[T]]"); a pattern naming several members at once ("is
  /// Opt[S32](..)" on "Some[S32] or None or GenDone") binds the value
  /// re-tagged as that narrower variant ("NarrowVariant"). Values are named
  /// "<label>.<what>.<uid>.<level>".
  static auto NarrowedPayloadPtr(
    llvm::Value *subject_ptr, Shared<TypeAst> subject_type, Shared<TypeAst> pattern_type,
    Scope const &scope, Str const &label, LlvmCtx *ctx) -> llvm::Value*;

  /// "source_tag" translated through "map" (each pair a source tag and the
  /// target tag for it), as a chain of selects, innermost first.
  static auto TranslateVariantTag(
    llvm::Value *source_tag, Vec<Pair<std::uint64_t, std::uint64_t>> const &map,
    Str const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// The variant at "source_ptr" re-tagged as "target" through "map", into a
  /// new zeroed slot: the tag stored, and the payload copied over, as much of
  /// it as the smaller of the two payloads holds. The tag is loaded as one of
  /// all the source's tags, which a narrowing's map does not cover. Widening
  /// and narrowing share this, each with its map as source tag to target tag.
  static auto RetagVariant(
    llvm::Value *source_ptr, TypeRef const &source, TypeRef const &target,
    Vec<Pair<std::uint64_t, std::uint64_t>> const &map, Scope const &scope,
    Str const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// For each member of the variant "members_of", in order, its index and its tag in the variant "in". None when "in"
  /// lacks one of them, or either is not a variant: widening maps the source's members into the target, narrowing
  /// the target's into the source.
  static auto MemberTagsIn(
    TypeRef const &members_of, TypeRef const &in,
    Scope const &scope) -> Opt<Vec<Pair<std::uint64_t, std::uint64_t>>>;

  /// A pattern can name a type narrower than any one alternative
  /// of its subject. For example, given a condition of the type
  /// "Opt[Opt[T]]", we need to allow "Some[Some[T]]" - ie inner
  /// variant narrowing.
  static auto NarrowedLevel(
    TypeAst const &pattern, TypeAst const &alt,
    Scope const &scope) -> Pair<Shared<TypeAst>, Shared<TypeAst>>;

  /// Get the LLVM pointer of the variant's tag, the variant structured as
  /// "{ tag, payload }". A simple GEP into the field indexed at 0.
  static auto GetVariantTagPtr(
    llvm::Value *llvm_variant_ptr, llvm::Type *llvm_variant_type,
    Str const &name, LlvmCtx *ctx) -> llvm::Value*;
}

/// [CHECKED]
auto spp::codegen::TranslateVariantTag(
  llvm::Value *source_tag, Vec<Pair<std::uint64_t, std::uint64_t>> const &map,
  Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // For an identity map, no translating needs to take place, so return the
  // current source tag.
  if (genex::all_of(map, [](auto const &m) { return m.first == m.second; })) {
    return source_tag;
  }

  // The default: the last entry's target tag, taken when no earlier entry
  // matches.
  const auto tag_type = GetVariantTagType(ctx);
  auto target_tag = static_cast<llvm::Value*>(
    llvm::ConstantInt::get(tag_type, map.back().second));

  // For each map entry, get the "from->to" mapping, and create a comparison
  // between the source tag value and the "from" type (by index). If they match,
  // select the "to" value, otherwise the current target (once found).
  for (auto i = map.size() - 1; i > 0; --i) {
    const auto from_tag = llvm::ConstantInt::get(tag_type, map[i - 1].first);
    const auto to_tag = llvm::ConstantInt::get(tag_type, map[i - 1].second);

    const auto matches = ctx->Builder.CreateICmpEQ(
      source_tag, from_tag, name + ".from.is");
    target_tag = ctx->Builder.CreateSelect(
      matches, to_tag, target_tag, name + ".to.tag");
  }
  return target_tag;
}

/// [CHECKED]
auto spp::codegen::RetagVariant(
  llvm::Value *source_ptr, TypeRef const &source, TypeRef const &target,
  Vec<Pair<std::uint64_t, std::uint64_t>> const &map, Scope const &scope,
  Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // Nothing to re-tag if the target has no members; and both types must have
  // an LLVM lowering.
  if (map.empty()) { return nullptr; }
  const auto source_llvm_type = GetLlvmTypeOf(source.WithoutConvention(), ctx);
  const auto target_llvm_type = GetLlvmTypeOf(target.WithoutConvention(), ctx);
  if (source_llvm_type == nullptr or target_llvm_type == nullptr) {
    Ice("variant has no llvm type while re-tagging");
  }

  // Load the variant tag from the source variant, using the source type. Then,
  // translate the source's tag, using the target's numbering.
  const auto source_count = analyse::utils::type_members::VariantMemberRefs(source, scope).size();
  const auto source_tag = LoadVariantTag(
    source_ptr, source_llvm_type, source_count, name + ".from.tag", ctx);
  const auto target_tag = TranslateVariantTag(source_tag, map, name, ctx);

  // Zero the slot first: a wider target's payload tail is not
  // copied, and a target with no payload is all tag.
  const auto target_slot = LlvmEntrySpill(llvm::Constant::getNullValue(target_llvm_type), name + ".to.slot", ctx);
  ctx->Builder.CreateStore(
    target_tag, GetVariantTagPtr(target_slot, target_llvm_type, name + ".to.tag.ptr", ctx));

  // The payload: as much as the smaller of the two holds.
  const auto source_struct = llvm::cast<llvm::StructType>(source_llvm_type);
  const auto target_struct = llvm::cast<llvm::StructType>(target_llvm_type);
  if (source_struct->getNumElements() < 2 or target_struct->getNumElements() < 2) { return target_slot; }
  auto const &dl = ctx->Module->getDataLayout();
  const auto source_payload_type = source_struct->getElementType(1);
  const auto target_payload_type = target_struct->getElementType(1);
  const auto size = std::min(
    dl.getTypeAllocSize(source_payload_type).getFixedValue(),
    dl.getTypeAllocSize(target_payload_type).getFixedValue());
  ctx->Builder.CreateMemCpy(
    GetVariantPayloadPtr(target_slot, target_llvm_type, name + ".to.payload.ptr", ctx),
    dl.getABITypeAlign(target_payload_type),
    GetVariantPayloadPtr(source_ptr, source_llvm_type, name + ".from.payload.ptr", ctx),
    dl.getABITypeAlign(source_payload_type),
    size);
  return target_slot;
}

/// [CHECKED]
auto spp::codegen::GetVariantTagType(
  LlvmCtx const *ctx) -> llvm::IntegerType* {
  // Every variant discriminates its members with the same integer width (64
  // bits). This allows it to be updated from a single place in the future.
  return llvm::Type::getIntNTy(*ctx->Context, kVariantTagBits);
}

/// [CHECKED]
auto spp::codegen::GetVariantIndexOfMember(
  TypeRef const &variant, TypeRef const &member,
  Scope const &scope) -> Opt<std::uint64_t> {
  using namespace analyse::utils;

  // Index the type in the list of member types of the variant. If assignable
  // into the member type, return that index. Otherwise, nullopt (not matched).
  const auto members = type_members::VariantMemberRefs(variant, scope);
  for (auto i = 0uz; i < members.size(); ++i) {
    if (type_compare::Assignable(members[i], member, scope, scope)) {
      return static_cast<std::uint64_t>(i);
    }
  }
  return Nullopt;
}

/// [CHECKED]
auto spp::codegen::GetVariantPayloadPtr(
  llvm::Value *llvm_variant_ptr, llvm::Type *llvm_variant_type, Str const &name,
  LlvmCtx *ctx) -> llvm::Value* {
  // The payload is the second field, behind the discriminant. GEP it by field
  // index, and return the pointer, not the value under it.
  return ctx->Builder.CreateStructGEP(
    llvm_variant_type, llvm_variant_ptr, 1, name);
}

/// [CHECKED]
auto spp::codegen::GetVariantTagPtr(
  llvm::Value *llvm_variant_ptr, llvm::Type *llvm_variant_type, Str const &name,
  LlvmCtx *ctx) -> llvm::Value* {
  // The tag is the first field, before the payload. GEP it by field index, and
  // return the pointer, not the value under it.
  return ctx->Builder.CreateStructGEP(
    llvm_variant_type, llvm_variant_ptr, 0, name);
}

/// [CHECKED]
auto spp::codegen::LoadVariantTag(
  llvm::Value *llvm_variant_ptr, llvm::Type *llvm_variant_type,
  const std::uint64_t member_count, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // The tag is the first field, before the payload: its pointer, then the
  // value underneath.
  const auto llvm_tag_ptr = GetVariantTagPtr(
    llvm_variant_ptr, llvm_variant_type, name + ".ptr", ctx);
  const auto llvm_tag_type = GetVariantTagType(ctx);
  const auto tag = ctx->Builder.CreateLoad(llvm_tag_type, llvm_tag_ptr, name);

  // Every variant is built holding one of its members ("StoreVariant", or the
  // zeroed slot of a re-tag), so the tag is one of theirs: "!range [0, n)" lets
  // a switch or comparison over it drop the cases no member has.
  if (member_count > 0) {
    tag->setMetadata(llvm::LLVMContext::MD_range, llvm::MDNode::get(*ctx->Context, {
      llvm::ConstantAsMetadata::get(llvm::ConstantInt::get(llvm_tag_type, 0)),
      llvm::ConstantAsMetadata::get(llvm::ConstantInt::get(llvm_tag_type, member_count))}));
  }
  return tag;
}

/// [CHECKED]
auto spp::codegen::BuildVariant(
  llvm::Value *llvm_member_val, llvm::Type *llvm_variant_type,
  const std::uint64_t index, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // Build a stack slot using the common alloca function, then reuse the "store
  // variant" functionality to emplace the variant into the slot. Return the
  // value out (via a load instruction on the slot).
  const auto llvm_slot = LlvmEntryAlloca(llvm_variant_type, name + ".slot", ctx);
  StoreVariant(llvm_slot, llvm_member_val, llvm_variant_type, index, name, ctx);
  return ctx->Builder.CreateLoad(llvm_variant_type, llvm_slot, name);
}

/// [CHECKED]
auto spp::codegen::StoreVariant(
  llvm::Value *llvm_slot, llvm::Value *llvm_member_val,
  llvm::Type *llvm_variant_type, const std::uint64_t index, Str const &name,
  LlvmCtx *ctx) -> void {
  // Store a null version of the variant type into the pre-created "slot" (a
  // stack alloca).
  ctx->Builder.CreateStore(
    llvm::Constant::getNullValue(llvm_variant_type), llvm_slot);

  // Store the index for the type in the pointer of the tag (ie write into the
  // pointer, so get, not load).
  ctx->Builder.CreateStore(
    llvm::ConstantInt::get(GetVariantTagType(ctx), index),
    GetVariantTagPtr(llvm_slot, llvm_variant_type, name + ".tag.ptr", ctx));

  // If a type has a value, write it into the slot. Some members, such as the
  // stateless "None", lower to nothing, so have no payload.
  if (llvm_member_val == nullptr or IsValuelessType(llvm_member_val->getType())) { return; }
  ctx->Builder.CreateStore(
    llvm_member_val,
    GetVariantPayloadPtr(llvm_slot, llvm_variant_type, name + ".payload.ptr", ctx));
}

auto spp::codegen::MemberTagsIn(
  TypeRef const &members_of, TypeRef const &in,
  Scope const &scope) -> Opt<Vec<Pair<std::uint64_t, std::uint64_t>>> {
  using namespace analyse::utils;
  if (not type_predicates::IsTypeVariant(members_of, scope) or not type_predicates::IsTypeVariant(in, scope)) {
    return Nullopt;
  }
  auto map = Vec<Pair<std::uint64_t, std::uint64_t>>();
  const auto members = type_members::VariantMemberRefs(members_of, scope);
  for (auto i = 0uz; i < members.size(); ++i) {
    const auto tag = GetVariantIndexOfMember(in, members[i], scope);
    if (not tag.has_value()) { return Nullopt; }
    map.emplace_back(static_cast<std::uint64_t>(i), *tag);
  }
  return map;
}

/// [CHECKED]
auto spp::codegen::WidenVariant(
  llvm::Value *source_ptr, TypeRef const &source, TypeRef const &target,
  Scope const &scope, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // Where each of the source's members sits in the target: one the target
  // lacks means this is not a widening. The map is source tag to target tag.
  const auto map = MemberTagsIn(source, target, scope);
  if (not map.has_value()) { return nullptr; }
  return RetagVariant(source_ptr, source, target, *map, scope, name, ctx);
}

/// [CHECKED]
auto spp::codegen::NarrowVariant(
  llvm::Value *source_ptr, TypeRef const &source, TypeRef const &target,
  Scope const &scope, Str const &name, LlvmCtx *ctx) -> llvm::Value* {
  // Where each of the target's members sits in the source: one the source
  // lacks means this is not a sub-variant. Swapped, so the map is source tag
  // to target tag, as widening's is.
  auto map = MemberTagsIn(target, source, scope);
  if (not map.has_value()) { return nullptr; }
  for (auto &[from, into] : *map) { std::swap(from, into); }
  return RetagVariant(source_ptr, source, target, *map, scope, name, ctx);
}

auto spp::codegen::NarrowedLevel(
  TypeAst const &pattern, TypeAst const &alt,
  Scope const &scope) -> Pair<Shared<TypeAst>, Shared<TypeAst>> {
  using namespace analyse::utils;
  const auto arg_at = [](TypeAst const &t, const std::size_t i) -> Shared<TypeAst> {
    auto const &args = t.LastTypePart()->GnArgGroup->Args;
    return i < args.size() ? args[i]->TypeVal : nullptr;
  };

  for (auto i = 0uz; i < pattern.LastTypePart()->GnArgGroup->Args.size(); ++i) {
    const auto p = arg_at(pattern, i);
    const auto a = arg_at(alt, i);
    // An argument can be absent on either side: the accessor above reads "TypeVal", which a comp argument
    // does not have, and the two argument lists need not be the same length.
    if (p == nullptr or a == nullptr) { continue; }

    // Check that a variant is being considered, and that
    // we don't have a direct (non-narrowing) match.
    if (not type_predicates::IsTypeVariant(TypeRef::ForKindCheck(*a, scope), scope)) { continue; }
    const auto a_ref = TypeRef::Of(*a, scope);
    const auto p_ref = TypeRef::Of(*p, scope);
    if (type_compare::TypeEq(a_ref, p_ref, scope, scope)) { continue; }
    if (GetVariantIndexOfMember(a_ref, p_ref, scope).has_value()) {
      return {p, a};
    }
  }
  return {nullptr, nullptr};
}

auto spp::codegen::NarrowFlowSymbol(
  analyse::scopes::VariableSymbol &flow, analyse::scopes::VariableSymbol const &cond, Shared<TypeAst> pattern_type,
  Scope const &scope, Str const &label, LlvmCtx *ctx) -> void {
  const auto payload = NarrowedPayloadPtr(cond.LlvmInfo->Alloca, cond.Type, std::move(pattern_type), scope, label, ctx);
  flow.LlvmInfo = MakeShared<LlvmVarSymbolInfo>();
  flow.LlvmInfo->Alloca = payload;
}

auto spp::codegen::NarrowedPayloadPtr(
  llvm::Value *subject_ptr, Shared<TypeAst> subject_type, Shared<TypeAst> pattern_type,
  Scope const &scope, Str const &label, LlvmCtx *ctx) -> llvm::Value* {
  using namespace analyse::utils;
  const auto uid = "." + spp::utils::Uid();

  // A borrowed subject's storage holds the address of the
  // variant rather than the variant.
  auto variant_ptr = subject_ptr;
  if (subject_type->GetConvention() != nullptr) {
    variant_ptr = ctx->Builder.CreateLoad(
      ctx->Builder.getPtrTy(), variant_ptr, label + ".subject" + uid);
  }

  // Each level of the pattern selects a member of the subject
  // it applies to, whose payload is the subject of the level
  // below ("Some[Some[T]]" on "Opt[Opt[T]]"). The walk lands on
  // the innermost payload, which is where the narrowed bindings
  // live.
  auto current_ptr = variant_ptr;

  for (auto level = 0uz; ; ++level) {
    // Named per level, and that matters: several values are
    // emitted for each one, and this build of llvm does not
    // handle a repeated value name well - reusing a single
    // uid across the levels made the whole pattern miscompile,
    // non-deterministically.
    const auto level_uid = uid + "." + std::to_string(level);
    const auto llvm_subject_ty = scope.FindTypeSymbol(
      subject_type->WithoutConvention().get())->LlvmInfo->LlvmType;
    SPP_ASSERT(llvm_subject_ty != nullptr);

    // A variant can hold a borrow as a member in its own
    // right ("&S32 or GenDone", which is what resuming a
    // "Gen[&S32]" gives), and then the convention is part
    // of what identifies the member rather than something
    // attached to the pattern, so the exact type is tried
    // first.
    const auto subject_ref = TypeRef::Of(*subject_type, scope);
    const auto pattern_ref = TypeRef::Of(*pattern_type, scope);
    auto tag = GetVariantIndexOfMember(
      subject_ref, pattern_ref, scope);
    if (not tag.has_value()) {
      tag = GetVariantIndexOfMember(
        subject_ref, pattern_ref.WithoutConvention(), scope);
    }

    // A pattern naming several of the subject's members at once
    // ("is Opt[S32](..)" on "Some[S32] or None or GenDone") is
    // not one member, so it binds the value re-tagged as that
    // narrower variant.
    if (not tag.has_value()) {
      // The pattern's tag check has already tested that the subject
      // holds one of the pattern's members.
      const auto narrowed = NarrowVariant(
        current_ptr, TypeRef::Of(*subject_type->WithoutConvention(), scope),
        pattern_ref.WithoutConvention(), scope, label + ".narrow" + level_uid, ctx);
      if (narrowed != nullptr) { current_ptr = narrowed; }
      break;
    }

    current_ptr = GetVariantPayloadPtr(
      current_ptr, llvm_subject_ty, label + ".payload" + level_uid, ctx);

    const auto alts = type_members::VariantMembers(
      *subject_type->WithoutConvention(), scope);
    if (*tag >= alts.size()) { break; }

    auto [next_pattern, next_subject] = NarrowedLevel(*pattern_type, *alts[*tag], scope);
    if (next_pattern == nullptr) { break; }
    pattern_type = std::move(next_pattern);
    subject_type = std::move(next_subject);
  }
  return current_ptr;
}
