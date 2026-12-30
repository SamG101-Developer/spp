module;
#include <spp/macros.hpp>

module spp.codegen.llvm_size;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.class_attribute_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_target;
import spp.utils.ice;
import spp.utils.numbers;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);

namespace spp::codegen {
  namespace {
    struct Layout {
      std::size_t Size;
      std::size_t Align;
    };
  }

  static auto RoundUpTo(const std::size_t size, const std::size_t align) -> std::size_t;

  /// The context the llvm types measured here are made in: analysis
  /// measures a type before (and without) any module of its own.
  static auto LayoutContext() -> llvm::LLVMContext&;

  /// The layout the selected target gives an llvm type: its
  /// allocation size and ABI alignment, as codegen lays it out
  /// (a 64-bit integer is 4-aligned on i386, 2-aligned on m68k).
  static auto LlvmLayout(llvm::Type *type) -> Layout;

  /// An integer's layout, by its width in bits.
  static auto IntLayout(unsigned bits) -> Layout;

  /// A pointer's layout.
  static auto PtrLayout() -> Layout;

  /// A fat pointer's layout: a function value, a mock or a "dyn"
  /// borrow, the data paired with the code or the vtable, so two
  /// pointers wide.
  static auto FatPtrLayout() -> Layout;

  static auto AggregateLayout(Vec<Layout> const &fields) -> Layout;

  static auto LayoutOf(
    ScopeManager const &sm, TypeRef const &ref) -> Layout;

  /// The width "w" of a sized number, if it is bound.
  static auto BoundWidthOf(
    TypeRef const &ref) -> Opt<unsigned>;
}

auto spp::codegen::RoundUpTo(const std::size_t size, const std::size_t align) -> std::size_t {
  return align <= 1 ? size : (size + align - 1) / align * align;
}

auto spp::codegen::LayoutContext() -> llvm::LLVMContext& {
  static auto context = llvm::LLVMContext();
  return context;
}

auto spp::codegen::LlvmLayout(llvm::Type *type) -> Layout {
  auto const &dl = TargetDataLayout();
  return Layout{.Size = dl.getTypeAllocSize(type).getFixedValue(), .Align = dl.getABITypeAlign(type).value()};
}

auto spp::codegen::IntLayout(const unsigned bits) -> Layout {
  return LlvmLayout(llvm::IntegerType::get(LayoutContext(), bits));
}

auto spp::codegen::PtrLayout() -> Layout {
  return LlvmLayout(llvm::PointerType::get(LayoutContext(), 0));
}

auto spp::codegen::FatPtrLayout() -> Layout {
  const auto ptr_ty = llvm::PointerType::get(LayoutContext(), 0);
  return LlvmLayout(llvm::StructType::get(LayoutContext(), {ptr_ty, ptr_ty}));
}

auto spp::codegen::AggregateLayout(Vec<Layout> const &fields) -> Layout {
  auto size = 0uz;
  auto align = 1uz;
  for (auto const &field : fields) {
    align = std::max(align, field.Align);
    size = RoundUpTo(size, field.Align) + field.Size;
  }
  return Layout{.Size = RoundUpTo(size, align), .Align = align};
}

auto spp::codegen::BoundWidthOf(
  TypeRef const &ref) -> Opt<unsigned> {
  // Read off the instance the symbol links to, so an alias ("S32") and a binding read as the type itself.
  auto const &sym = *ref.Symbol->AsBound();
  auto const *const inst = sym.LinkedScope != nullptr ? sym.LinkedScope->LinkedTypeSymbol.get() : nullptr;
  const auto w = inst != nullptr ? analyse::scopes::U64Of(inst->CompArgId("w")) : Nullopt;
  return w.has_value() ? Opt<unsigned>(static_cast<unsigned>(*w)) : Nullopt;
}

auto spp::codegen::ShapeWidthOf(
  TypeRef const &ref) -> unsigned {
  return BoundWidthOf(ref).value();
}

auto spp::codegen::ShapeOf(
  TypeRef const &ref, analyse::scopes::Scope const &scope) -> TypeShape {
  using namespace asts::generate::common_types_precompiled;
  using namespace analyse::utils::type_predicates;
  if (ref.Symbol == nullptr) { return TypeShape::Unlaid; }
  auto const &sym = *ref.Symbol->AsBound();
  const auto is = [&](asts::TypeAst const &tmpl) { return ref.IsA(tmpl, scope); };

  // A generic parameter still unbound ("T" in a template) stands for no type yet.
  if (sym.IsGn()) { return TypeShape::Unlaid; }

  // A mock first: reached through its scope it has an empty definition, which would read as a struct.
  if (sym.IsMock()) { return TypeShape::FnPair; }
  if (is(*VOID)) { return TypeShape::Void; }
  if (is(*BOOL)) { return TypeShape::Bool; }
  if (IsTypeDynPointer(ref, scope)) { return TypeShape::DynPtr; }
  if (IsTypePointer(ref, scope)) { return TypeShape::Ptr; }
  if (is(*SIZED_INTEGER)) { return BoundWidthOf(ref).has_value() ? TypeShape::Int : TypeShape::Unlaid; }
  if (is(*F8)) { return TypeShape::F8; }
  if (is(*SIZED_FLOAT)) { return BoundWidthOf(ref).has_value() ? TypeShape::Float : TypeShape::Unlaid; }
  if (is(*ARR)) { return TypeShape::Array; }
  if (is(*GENERATED)) { return TypeShape::Generated; }
  if (IsTypeGenerator(ref, scope)) { return TypeShape::Handle; }
  if (IsTypeFunction(ref, scope)) { return TypeShape::FnPair; }
  if (is(*VAR)) { return TypeShape::Variant; }
  if (IsTypeTuple(ref, scope)) { return TypeShape::Tuple; }

  // A type with no scope behind it has no attributes to walk: a bare generic parameter, reached while a template is
  // measured (a template is never laid out for real).
  return sym.LinkedScope != nullptr ? TypeShape::Struct : TypeShape::Unlaid;
}

auto spp::codegen::LayoutOf(
  ScopeManager const &sm, TypeRef const &ref) -> Layout {
  //
  using analyse::utils::type_members::VariantMemberRefs;
  using analyse::utils::type_predicates::IsTypeDynBorrow;
  auto const &scope = *sm.CurrentScope;

  // Borrows (mapped to pointers) are pointer-sized, a
  // borrowed binding ("T=&S32") included.
  if (ref.IsBorrowed()) {
    return IsTypeDynBorrow(ref, scope) ? FatPtrLayout() : PtrLayout();
  }

  // Each shape measures as the llvm type it lowers to (see "RegisterLlvmTypeInfo"). A binding is measured as its
  // bound type.
  switch (ShapeOf(ref, scope)) {
    case TypeShape::Unlaid:
    case TypeShape::Void:
      return Layout{.Size = 0, .Align = 1};
    case TypeShape::Bool:
      return IntLayout(1);
    case TypeShape::F8:
      return IntLayout(8);
    case TypeShape::Int:
      return IntLayout(ShapeWidthOf(ref));
    case TypeShape::Float:
      return LlvmLayout(llvm::Type::getFloatingPointTy(
        LayoutContext(), utils::numbers::FloatSemantics(std::format("f{}", ShapeWidthOf(ref)))));
    case TypeShape::Ptr:
    case TypeShape::Handle:
      return PtrLayout();
    case TypeShape::DynPtr:
    case TypeShape::FnPair:
    case TypeShape::Generated:
      return FatPtrLayout();

    // An array holds its elements end to end, each padded up to the element alignment, and is aligned like one
    // element. The length and the element type are the instantiation's own bindings of "n" and "T".
    case TypeShape::Array: {
      auto const &sym = *ref.Symbol->AsBound();
      const auto length = U64Of(sym.CompArgId("n")).value();
      const auto element_layout = LayoutOf(sm, sym.TypeArgRef("T"));
      return Layout{.Size = element_layout.Size * static_cast<std::size_t>(length), .Align = element_layout.Align};
    }

    // A tuple lowers to a struct of its generic arguments, keeping declaration order, so the elements are laid out in
    // that order rather than being sorted the way a class's attributes are.
    case TypeShape::Tuple: {
      auto elem_layouts = Vec<Layout>();
      for (auto const &elem : ref.Symbol->AsBound()->TypeArgRefs()) { elem_layouts.emplace_back(LayoutOf(sm, elem)); }
      return AggregateLayout(elem_layouts);
    }

    // A variant lowers to its tag paired with a payload buffer wide enough for its largest member, built out of the
    // widest integer any member needs to be aligned to, up to "kMaxVariantPayloadAlign". Its members are read from
    // the instantiation's own name, which an alias shares through the scope it links to.
    case TypeShape::Variant: {
      auto max_size = 0uz;
      auto max_align = 1uz;
      auto const &cls = *ref.Symbol->AsBound()->LinkedSymbol();
      const auto self_ref = TypeRef::Of(const_cast<analyse::scopes::TypeSymbol&>(cls), scope);
      for (auto const &member : VariantMemberRefs(self_ref, scope)) {
        const auto inner_layout = LayoutOf(sm, member);
        max_size = std::max(max_size, inner_layout.Size);
        max_align = std::max(max_align, inner_layout.Align);
      }
      const auto payload_elem = IntLayout(static_cast<unsigned>(std::min(max_align, kMaxVariantPayloadAlign) * 8));
      const auto payload_size = (max_size + payload_elem.Size - 1) / payload_elem.Size * payload_elem.Size;
      return AggregateLayout(Vec{IntLayout(kVariantTagBits), Layout{.Size = payload_size, .Align = payload_elem.Align}});
    }

    // The attributes of a class, in the order the S++ layout puts them in: widest alignment first, then largest,
    // which is what minimizes the padding between them.
    case TypeShape::Struct: {
      analyse::utils::type_members::QueryHoldsNoSelf(*ref.Symbol->AsBound(), sm);
      auto attr_layouts = Vec<Layout>();
      for (auto const &attr : analyse::utils::type_members::GetAllAttrs(*ref.Symbol->AsBound())) {
        attr_layouts.emplace_back(LayoutOf(sm, spp::get<1>(attr)));
      }
      attr_layouts |= genex::actions::stable_sort([](auto const &a, auto const &b) {
        return a.Align != b.Align ? a.Align > b.Align : a.Size > b.Size;
      });
      return AggregateLayout(attr_layouts);
    }

    default:
      Ice("unknown type shape in \"LayoutOf\"");
  }
}

auto spp::codegen::SizeOf(
  ScopeManager const &sm, TypeRef const &ref) -> std::size_t {
  // The size of a type is the size of the object it lowers to,
  // padding included.
  return LayoutOf(sm, ref).Size;
}

auto spp::codegen::AlignOf(
  ScopeManager const &sm, TypeRef const &ref) -> std::size_t {
  // The alignment of a type is the alignment of the object it lowers to.
  return LayoutOf(sm, ref).Align;
}
