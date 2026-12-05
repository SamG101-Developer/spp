module;
#include <spp/macros.hpp>

module spp.codegen.llvm_size;
import spp.analyse.scopes.comp_key;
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

auto spp::codegen::LayoutOf(
  ScopeManager const &sm, TypeRef const &ref) -> Layout {
  //
  using namespace spp;
  using codegen::Layout;
  using analyse::scopes::TypeRef;
  using analyse::utils::type_members::VariantMemberRefs;
  using analyse::utils::type_predicates::IsTypeArray;
  using analyse::utils::type_predicates::IsTypeFunction;
  using analyse::utils::type_predicates::IsTypePointer;
  using analyse::utils::type_predicates::IsTypeGenerator;
  using analyse::utils::type_predicates::IsTypeTuple;
  using analyse::utils::type_predicates::IsTypeDynBorrow;
  using analyse::utils::type_predicates::IsTypeVariant;
  using namespace asts::generate::common_types_precompiled;
  auto const &scope = *sm.CurrentScope;

  // Borrows (mapped to pointers) are pointer-sized, a
  // borrowed binding ("T=&S32") included.
  if (ref.IsBorrowed()) {
    return IsTypeDynBorrow(ref, scope) ? FatPtrLayout() : PtrLayout();
  }

  // A type resolving to nothing has nothing to measure. (A
  // "$" mock, a function used as a value, is registered
  // globally, so it always resolves.) A binding is measured
  // as its bound type.
  if (ref.Symbol == nullptr) {
    return Layout{.Size = 0, .Align = 1};
  }
  auto const &sym = *ref.Symbol->AsBound();

  // A scalar is matched by identity: the scope a symbol
  // links to is the type itself, reached alike through an
  // alias ("S32" is an instance of "SizedInteger") or a
  // binding. Not by template, which every sized integer
  // shares.
  const auto IsScalar = [&sm, &sym](asts::TypeAst const &name) {
    const auto name_sym = sm.GlobalScope()->FindTypeSymbol(&name);
    return name_sym != nullptr and sym.LinkedScope != nullptr and sym.LinkedScope == name_sym->LinkedScope;
  };

  // Void is 0 bytes.
  if (IsScalar(*VOID)) { return Layout{0, 1}; }

  // The numbers measure as the llvm types they lower to (see
  // "RegisterLlvmTypeInfo"): Bool an "i1", an integer its "iN",
  // "F8" its bits (an "i8"), a float the llvm float of its format.
  const auto FloatLayout = [](const unsigned bits) {
    return LlvmLayout(llvm::Type::getFloatingPointTy(
      LayoutContext(), utils::numbers::FloatSemantics(std::format("f{}", bits))));
  };
  // A sized integer or float of any width "w" ("SizedIntegerSigned[24_u32]" too), read as lowering reads it.
  if (IsScalar(*BOOL)) { return IntLayout(1); }
  if (IsScalar(*F8)) { return IntLayout(8); }
  const auto width = [&sym] -> Opt<unsigned> {
    auto const *const inst = sym.LinkedScope != nullptr ? sym.LinkedScope->LinkedTypeSymbol.get() : nullptr;
    const auto w = inst != nullptr ? analyse::scopes::U64Of(inst->CompArgId("w")) : Nullopt;
    return w.has_value() ? Opt<unsigned>(static_cast<unsigned>(*w)) : Nullopt;
  };
  if (ref.IsA(*SIZED_INTEGER, scope)) {
    if (const auto w = width(); w.has_value()) { return IntLayout(*w); }
  }
  if (ref.IsA(*SIZED_FLOAT, scope)) {
    if (const auto w = width(); w.has_value()) { return FloatLayout(*w); }
  }

  // A mock is a function used as a value, so it shares a
  // function value's shape. "Generated[Yield]" is lowered to
  // the same pair (see "RegisterLlvmTypeInfo"), though it is
  // declared with no attributes to walk.
  if (IsTypeFunction(ref, scope) or sym.IsMock() or ref.IsA(*GENERATED, scope)) {
    return FatPtrLayout();
  }

  // "NonNull[T]" and "Ptr[T]" are lowered to a bare llvm
  // pointer rather than to a struct wrapping one (see
  // "RegisterLlvmTypeInfo"), so they measure as a pointer;
  // walking their attributes would measure them as empty.
  if (analyse::utils::type_predicates::IsTypeDynPointer(ref, scope)) { return FatPtrLayout(); }
  if (IsTypePointer(ref, scope)) {
    return PtrLayout();
  }

  // A generator is *not* a fat pointer: it is the bare
  // "llvm.coro.begin" handle, one pointer wide. The frame
  // it refers to belongs to the llvm coroutine intrinsics.
  if (IsTypeGenerator(ref, scope)) {
    return PtrLayout();
  }

  // An array holds its elements end to end, each padded up to
  // the element alignment, and is aligned like one element.
  // The length and the element type are the instantiation's
  // own bindings of "n" and "T".
  if (IsTypeArray(ref, scope)) {
    const auto length = U64Of(sym.CompArgId("n")).value();
    const auto element_layout = LayoutOf(sm, sym.TypeArgRef("T"));
    return Layout{.Size = element_layout.Size * static_cast<std::size_t>(length), .Align = element_layout.Align};
  }

  // A tuple's and a variant's arguments are left positional,
  // so they have no bindings to read; they are read from the
  // instantiation's own name, which an alias shares through
  // the scope it links to.
  auto const &cls = *sym.LinkedSymbol();

  // A tuple lowers to a struct of its generic arguments, keeping declaration order, so the elements are laid out in
  // that order rather than being sorted the way a class's attributes are.
  if (IsTypeTuple(ref, scope)) {
    const auto elems = sym.TypeArgRefs();
    auto elem_layouts = Vec<Layout>();
    elem_layouts.reserve(elems.size());
    for (auto const &elem : elems) {
      elem_layouts.emplace_back(LayoutOf(sm, elem));
    }
    return AggregateLayout(elem_layouts);
  }

  // A variant lowers to a discriminant (an "i64", see
  // "GetVariantTagType") paired with a payload buffer wide
  // enough for its largest member, built out of the widest
  // integer any member needs to be aligned to, up to 16 bytes
  // (see "RegisterLlvmTypeInfo").
  if (IsTypeVariant(ref, scope)) {
    auto max_size = 0uz;
    auto max_align = 1uz;
    const auto self_ref = TypeRef::Of(const_cast<analyse::scopes::TypeSymbol&>(cls), scope);
    for (auto const &member : VariantMemberRefs(self_ref, scope)) {
      const auto inner_layout = LayoutOf(sm, member);
      max_size = std::max(max_size, inner_layout.Size);
      max_align = std::max(max_align, inner_layout.Align);
    }

    const auto payload_elem = IntLayout(static_cast<unsigned>(std::min(max_align, 16uz) * 8));
    const auto payload_size = (max_size + payload_elem.Size - 1) / payload_elem.Size * payload_elem.Size;
    return AggregateLayout(Vec{IntLayout(64), Layout{.Size = payload_size, .Align = payload_elem.Align}});
  }

  // A type with no scope behind it has no attributes to walk;
  // a bare generic parameter reached while a template being
  // measured is the usual case. "GetAllAttrs" would read the
  // superimposition list off the scope it does not have, so
  // provide an empty layout instead (a template is never laid
  // out for real anyway)
  if (sym.LinkedScope == nullptr) {
    return Layout{.Size = 0, .Align = 1};
  }

  // Otherwise lay out the attributes of the struct/class, in
  // the order the S++ layout puts them in: widest alignment
  // first, then largest, which is what minimizes the padding
  // between them.
  auto attr_layouts = Vec<Layout>();
  for (auto const &attr : analyse::utils::type_members::GetAllAttrs(sym)) {
    attr_layouts.emplace_back(LayoutOf(sm, spp::get<1>(attr)));
  }
  attr_layouts |= genex::actions::stable_sort([](auto const &a, auto const &b) {
    return a.Align != b.Align ? a.Align > b.Align : a.Size > b.Size;
  });
  return AggregateLayout(attr_layouts);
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
