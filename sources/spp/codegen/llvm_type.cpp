module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.codegen.llvm_type;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.boolean_literal_ast;
import spp.asts.class_prototype_ast;
import spp.asts.convention_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_prototype_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_size;
import spp.codegen.llvm_sym_info;
import spp.codegen.llvm_variant;
import spp.lex.tokens;
import spp.utils.functions;
import spp.utils.ice;
import spp.utils.numbers;
import spp.utils.types;
import genex;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, TypeAst);

namespace spp::codegen {
  /// Given a source symbol, and a different target symbol ("Self" binding etc),
  /// copy fields off the source to the target that are needed for the complete
  /// LLVM type information - the llvm type and the field index map.
  static auto AdoptLlvmTypeInfo(
    LlvmTypeSymbolInfo &target, LlvmTypeSymbolInfo const &source) -> void;

  /// The LLVM type of "type_sym", lowered now if nothing has yet. A
  /// generic binding held by a borrow ("T=&Str") is the opaque
  /// pointer type: a caller that dropped its ref's own convention
  /// ("WithoutConvention") still gets the binding's. Everything
  /// outside asks "GetLlvmTypeOf" with a "TypeRef".
  static auto LlvmTypeOfSymbol(
    TypeSymbol const &type_sym, LlvmCtx const *ctx) -> llvm::Type*;
}

/// [CHECKED]
auto spp::codegen::AdoptLlvmTypeInfo(
  LlvmTypeSymbolInfo &target, LlvmTypeSymbolInfo const &source) -> void {
  // Copy the llvm type and field index map from the source symbol into the
  // target symbol.
  target.LlvmType = source.LlvmType;
  target.FieldIndexMap = source.FieldIndexMap;
}

/// [CHECKED]
auto spp::codegen::LlvmTypeOfSymbol(
  TypeSymbol const &type_sym, LlvmCtx const *ctx) -> llvm::Type* {
  // A borrow is a pointer to the borrowee whatever the borrowee is, so nothing
  // has to be lowered to answer for it.
  if (type_sym.Convention != asts::ConventionTag::MOV) {
    return llvm::PointerType::get(*ctx->Context, 0);
  }

  // Otherwise lower it now if nothing has yet, or finish it if it is still the
  // empty struct a class is given when it is registered: its own stage 10 may
  // not have run yet (another module's), and a struct with no body has no size,
  // which a layout around it would ask for. Types are minted right through
  // monomorphisation and code generation, so asking for the type is what makes
  // it exist.
  const auto llvm_type = type_sym.LlvmInfo->LlvmType;
  const auto placeholder = llvm::dyn_cast_or_null<llvm::StructType>(llvm_type);
  const auto unfinished = llvm_type == nullptr
    or (placeholder != nullptr and placeholder->isOpaque());
  if (unfinished and ctx->Sm != nullptr) {
    EnsureLlvmTypeComplete(type_sym, *ctx->Sm, ctx);
  }
  return type_sym.LlvmInfo->LlvmType;
}

/// [CHECKED]
auto spp::codegen::RegisterLlvmTypeInfo(
  Scope const *scope, ScopeManager const &sm, LlvmCtx const *ctx) -> void {
  // Get the class symbol from the scope that owns it. This pulls the correct
  // generic instantiation for struct types.
  const auto cls_sym = scope->LinkedTypeSymbol;
  auto &lowered = cls_sym->LlvmInfo->LlvmType;

  // Asked of the symbol as it stands ("ForKindCheck"), so nothing is instantiated to classify it.
  const auto shape = ShapeOf(TypeRef::ForKindCheck(*cls_sym, *scope), *scope);
  switch (shape) {
    // A template or a number with no width bound has no layout yet.
    case TypeShape::Unlaid:
      return;
    case TypeShape::Void:
      lowered = VoidStructType(ctx);
      return;
    case TypeShape::Bool:
      lowered = llvm::Type::getInt1Ty(*ctx->Context);
      return;

    // An integer is an "iN" (llvm integers carry no signedness). "F8" is its bits, an "i8": llvm has no 8-bit float,
    // so it is converted by "fpext" and "fptrunc" ("EmitF8Decode", "EmitF8Encode"), and has no arithmetic. A float is
    // the llvm float of its format.
    case TypeShape::Int:
      lowered = llvm::Type::getIntNTy(*ctx->Context, ShapeWidthOf(TypeRef::ForKindCheck(*cls_sym, *scope)));
      return;
    case TypeShape::F8:
      lowered = llvm::Type::getInt8Ty(*ctx->Context);
      return;
    case TypeShape::Float:
      lowered = llvm::Type::getFloatingPointTy(*ctx->Context, utils::numbers::FloatSemantics(
        std::format("f{}", ShapeWidthOf(TypeRef::ForKindCheck(*cls_sym, *scope)))));
      return;

    // "NonNull[T]", "Ptr[T]" and a generator's "llvm.coro.begin" handle are a bare pointer; "NonNull[dyn W]", a
    // "Fun*" type (closures share it: one uniform system for function storage), a mock and "Generated[Yield]" are
    // two.
    case TypeShape::Ptr:
    case TypeShape::Handle:
      lowered = llvm::PointerType::get(*ctx->Context, 0);
      return;
    case TypeShape::DynPtr:
    case TypeShape::FnPair:
    case TypeShape::Generated:
      lowered = FatPtrType(ctx);
      return;

    // "Arr[T, n]" is "[n x T]". The template has no layout; the instance's element type and length are needed.
    case TypeShape::Array: {
      if (not cls_sym->IsConcrete or cls_sym->InstanceOf == nullptr) { return; }
      const auto length = analyse::scopes::U64Of(cls_sym->CompArgId("n"));
      const auto elem_ref = cls_sym->TypeArgRef("T");
      if (length.has_value() and elem_ref.Symbol != nullptr) {
        EnsureLlvmTypeComplete(*elem_ref.Symbol, sm, ctx);
        if (const auto elem_llvm_type = GetLlvmTypeOf(elem_ref, ctx); elem_llvm_type != nullptr) {
          lowered = llvm::ArrayType::get(elem_llvm_type, *length);
        }
      }
      return;
    }

    case TypeShape::Variant:
    case TypeShape::Tuple:
    case TypeShape::Struct:
      break;

    default:
      Ice("unknown type shape in \"RegisterLlvmTypeInfo\"");
  }

  // If the type already exists in LLVM, skip.
  if (const auto llvm_type = llvm::StructType::getTypeByName(
    *ctx->Context, mangle::MangleTypeName(*cls_sym));
    llvm_type != nullptr) {
    cls_sym->LlvmInfo->LlvmType = llvm_type;
    return;
  }

  // Lower S++ "Var" (the "A or B" variant type) to a { tag, payload } pair.
  // This includes all sorts of internal processing for tag setup.
  if (shape == TypeShape::Variant) {
    const auto cls_ref = TypeRef::Of(*cls_sym, *scope);
    const auto struct_type = llvm::StructType::create(
      *ctx->Context, mangle::MangleTypeName(*cls_sym));
    cls_sym->LlvmInfo->LlvmType = struct_type;

    auto const &dl = ctx->Module->getDataLayout();
    auto max_size = static_cast<std::uint64_t>(0);
    auto max_align = static_cast<std::uint64_t>(1);

    // The members are named relative to the variant, so they are measured from
    // the variant's own scope rather than from wherever the registration walk
    // happens to be.
    const auto member_sm = sm.NewManagerAt(const_cast<Scope*>(scope));

    for (auto const &member : analyse::utils::type_members::VariantMemberRefs(
           cls_ref, *scope)) {
      const auto member_sym = member.Symbol;
      if (member_sym == nullptr) { continue; }

      // A variant can be registered before its members are, so lower any member
      // still missing its llvm type.
      EnsureLlvmTypeComplete(*member_sym, member_sm, ctx);
      const auto member_llvm_type = GetLlvmTypeOf(member, ctx);
      if (member_llvm_type == nullptr or not member_llvm_type->isSized()) { continue; }
      max_size = std::max(max_size, dl.getTypeAllocSize(member_llvm_type).getFixedValue());
      max_align = std::max(max_align, dl.getABITypeAlign(member_llvm_type).value());
    }

    // Build the payload out of the widest integer any member needs to be
    // aligned to, rather than out of bytes: a "[n x i8]" buffer is only ever
    // byte-aligned, so storing a member into it would be under-aligned.
    const auto payload_elem_type = llvm::Type::getIntNTy(
      *ctx->Context, static_cast<unsigned>(std::min<std::uint64_t>(max_align, kMaxVariantPayloadAlign) * 8));
    const auto payload_elem_size = dl.getTypeAllocSize(payload_elem_type).getFixedValue();
    const auto payload_type = llvm::ArrayType::get(
      payload_elem_type, (max_size + payload_elem_size - 1) / payload_elem_size);

    struct_type->setBody({GetVariantTagType(ctx), payload_type}, false);
    return;
  }

  // Empty struct, will fill in stage_10 when all attributes'
  // types have been generated.
  cls_sym->LlvmInfo->LlvmType = llvm::StructType::create(
    *ctx->Context, mangle::MangleTypeName(*cls_sym));
}

/// [CHECKED]
auto spp::codegen::GetLlvmTypeOf(
  TypeRef const &ref, LlvmCtx const *ctx) -> llvm::Type* {
  // Return the opaque pointer for a borrowed type, otherwise use the internal
  // method to get the type off of the symbol.
  IMPORT_UTILS;
  if (ref.IsBorrowed()) {
    if (ctx->Sm != nullptr and type_predicates::IsTypeDynBorrow(ref, *ctx->Sm->CurrentScope)) {
      return FatPtrType(ctx);
    }
    return llvm::PointerType::get(*ctx->Context, 0);
  }
  return ref.Symbol != nullptr ? LlvmTypeOfSymbol(*ref.Symbol, ctx) : nullptr;
}

auto spp::codegen::FatPtrType(
  LlvmCtx const *ctx) -> llvm::StructType* {
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  return llvm::StructType::get(*ctx->Context, {ptr_ty, ptr_ty});
}

/// [CHECKED]
auto spp::codegen::EnsureLlvmTypeComplete(
  TypeSymbol const &type_sym, ScopeManager const &sm,
  LlvmCtx const *ctx) -> void {
  // A symbol that names another type without carrying its prototype, like
  // "Self" which links to the class it stands for, is completed as that class,
  // and then adopts the result.
  auto linked_sym = type_sym.AsBound();

  // An alias ("type Opt[T] = Some[T] or None") has a prototype of its own, but
  // it is the target that has the layout, so adjust the symbol accordingly.
  if (type_sym.LlvmInfo->LlvmType == nullptr and type_sym.Alias != nullptr) {
    if (const auto target = type_sym.AliasTarget(*sm.CurrentScope); target != &type_sym) {
      linked_sym = target;
    }
  }

  if (linked_sym != &type_sym) {
    // Stand-ins can name each other - the "Self" of a scope whose class scope
    // carries another "Self" - and following the chain would then never end.
    thread_local auto in_progress = Set<TypeSymbol const*>();
    const auto entry = spp::utils::functions::ScopedInsert(in_progress, &type_sym);
    if (not entry.Inserted()) { return; }
    EnsureLlvmTypeComplete(*linked_sym, sm, ctx);
    AdoptLlvmTypeInfo(*type_sym.LlvmInfo, *linked_sym->LlvmInfo);
    return;
  }

  // Nothing to complete without a prototype behind the symbol (a bare generic
  // parameter, for example).
  if (type_sym.Type == nullptr) { return; }

  // Ensure the type is complete. This is an on-demand walk of the type's
  // definition, including fields.
  if (type_sym.LlvmInfo->LlvmType == nullptr) {
    RegisterLlvmTypeInfo(
      type_sym.LinkedScope != nullptr ? type_sym.LinkedScope : type_sym.Type->GetAstScope(),
      sm, ctx);

    // A symbol standing in for another type - a generic parameter bound to one,
    // "T" inside an instantiation - needs to adopt the result.
    if (type_sym.LlvmInfo->LlvmType == nullptr and type_sym.LinkedSymbol() != &type_sym) {
      AdoptLlvmTypeInfo(*type_sym.LlvmInfo, *type_sym.LinkedSymbol()->LlvmInfo);
    }
  }

  // Only a named struct can be half-built; everything else is complete the
  // moment it is lowered. A struct that is still opaque is the placeholder a
  // class gets at registration, waiting for Stage10 to derive its body.
  const auto struct_type = llvm::dyn_cast_or_null<llvm::StructType>(
    type_sym.LlvmInfo->LlvmType);
  if (struct_type == nullptr or not struct_type->isOpaque()) { return; }

  // Laying the body out asks for the sizes of the attributes, which comes back
  // through here for each of them, so a type that contains itself would recurse
  // forever. Prevent this with a guard, which also comes out on a throw
  // ("FillLlvmLayout" raises an "!ffi" class's attribute errors).
  thread_local auto in_progress = Set<llvm::StructType const*>();
  const auto entry = spp::utils::functions::ScopedInsert(in_progress, struct_type);
  if (not entry.Inserted()) { return; }
  type_sym.Type->FillLlvmLayout(&sm, &type_sym, ctx);
}

/// [CHECKED]
auto spp::codegen::IsValuelessType(llvm::Type const *type) -> bool {
  return type == nullptr or type->isVoidTy();
}

auto spp::codegen::VoidStructType(LlvmCtx const *ctx) -> llvm::StructType* {
  return llvm::StructType::get(*ctx->Context);
}

auto spp::codegen::VoidStructValue(LlvmCtx const *ctx) -> llvm::Constant* {
  return llvm::ConstantStruct::get(VoidStructType(ctx), {});
}

auto spp::codegen::DeclaredReturnType(llvm::Type *type, LlvmCtx const *ctx) -> llvm::Type* {
  return type == VoidStructType(ctx) ? llvm::Type::getVoidTy(*ctx->Context) : type;
}
