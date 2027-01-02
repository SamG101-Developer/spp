module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_size;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);

namespace spp::codegen {
  /// How a value of a type is held: the one classification that lowering
  /// ("RegisterLlvmTypeInfo"), layout ("LayoutOf") and debug info
  /// ("DebugTypeOf") each switch over, so the three cannot disagree on what a
  /// type is (a wrong size is no build error, only a wrong allocation).
  SPP_EXP_CLS enum class TypeShape {
    Unlaid, ///< Nothing to lay out: a template, an unbound generic, a number with no width bound.
    Void, ///< "Void": no value.
    Bool, ///< "Bool": an "i1".
    Int, ///< "SizedInteger" of width "w" ("ShapeWidthOf"): an "iw".
    F8, ///< FP8 (E4M3), held as its bits: an "i8".
    Float, ///< "SizedFloat" of width "w": the llvm float of that format.
    Ptr, ///< "NonNull[T]", "Ptr[T]": a bare pointer.
    DynPtr, ///< "NonNull[dyn W]": the pointer beside the vtable.
    FnPair, ///< A "Fun*" type or a mock (a closure's or a function value's type): "{fn, env}".
    Generated, ///< "Generated[Yield]": two pointers, though declared with no attributes.
    Handle, ///< "Gen"/"GenOnce": the bare coroutine handle.
    Array, ///< "Arr[T, n]".
    Tuple, ///< A tuple: a struct of its elements, in order.
    Variant, ///< "A or B": a tag beside a payload.
    Struct, ///< Any other class: a struct of its attributes.
  };

  /// The size and alignment of a type, in bytes.
  SPP_EXP_CLS struct Layout {
    std::size_t Size;
    std::size_t Align;
  };

  /// The shape of "ref", a type held by value, named in "scope".
  SPP_EXP_FUN auto ShapeOf(
    TypeRef const &ref, Scope const &scope) -> TypeShape;

  /// The width "w" of an "Int" or "Float" shaped type.
  SPP_EXP_FUN auto ShapeWidthOf(
    TypeRef const &ref) -> unsigned;

  /// A variant's tag width in bits, and the widest alignment its payload is
  /// built for: lowering and layout read the same two. More than 16 bytes of
  /// alignment is vector/extended precision territory, which the layout does
  /// not model.
  SPP_EXP_CMP constexpr unsigned kVariantTagBits = 64;
  SPP_EXP_CMP constexpr std::size_t kMaxVariantPayloadAlign = 16;

  /// Determine the size of a type based on byte size, as a value of it is held.
  /// A borrow is a pointer, so fixed size depending on the platform's pointer
  /// size
  SPP_EXP_FUN auto SizeOf(
    ScopeManager const &sm, TypeRef const &ref) -> std::size_t;

  /// Determine the alignment of a type based on bytes.
  SPP_EXP_FUN auto AlignOf(
    ScopeManager const &sm, TypeRef const &ref) -> std::size_t;
}
