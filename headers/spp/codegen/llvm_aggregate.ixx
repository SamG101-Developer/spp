module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_aggregate;
import spp.utils.types;
import llvm;
import std;

use(spp::codegen, struct LlvmCtx);

/// Building a tuple's, an array's or an object's value from its elements: one
/// constant when it can be, a stack slot otherwise, and a packed constant laid
/// out as the slot's type when a constant element is shaped otherwise (a
/// variant member).
namespace spp::codegen {
  /// A tuple or array of "type" holding each element at its physical index. A
  /// constant element of another shape than its slot's (a variant member built
  /// as a packed struct) makes the whole aggregate one too, laid out as "type".
  /// So "arr: Arr[Opt[Str]]" being assigned "= [Some[Str]()]".
  SPP_EXP_FUN auto BuildAggregate(
    llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> const &elems,
    llvm::Twine const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// A literal's tuple, array or object of "type", as "BuildAggregate", built in a stack slot of the enclosing
  /// function (each element stored, the whole loaded back) unless it can be a constant: in a constant context, where
  /// a slot no element fills is null, or when every slot is filled by a constant of its own type. A stored
  /// "insertvalue" of 1 KiB or more Ices LLVM, so a non-constant literal is never built as one.
  SPP_EXP_FUN auto BuildAggregateInMemory(
    llvm::Type *type, Vec<Pair<unsigned, llvm::Value*>> elems, llvm::Twine const &name, LlvmCtx *ctx) -> llvm::Value*;

  /// A constant laid out byte for byte as "type", from constants
  /// at byte offsets in it: a packed struct of them, with zero
  /// bytes between and after. A constant aggregate is built so
  /// when one of its parts is not of its slot's own type: a
  /// variant's payload holding a member, which LLVM cannot read
  /// as the payload's integers once the member holds a pointer.
  SPP_EXP_FUN auto PackedConstant(
    llvm::Type *type, Vec<Pair<std::uint64_t, llvm::Constant*>> const &parts, LlvmCtx *ctx) -> llvm::Constant*;

  /// The byte offset of field "index" of the struct "type".
  SPP_EXP_FUN auto FieldOffset(llvm::Type *type, unsigned index, LlvmCtx *ctx) -> std::uint64_t;
}
