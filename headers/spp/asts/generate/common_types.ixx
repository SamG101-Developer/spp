module;
#include <spp/macros.hpp>

export module spp.asts.generate.common_types;
import spp.utils.types;
import std;

use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TypeAst);

namespace spp::asts::generate::common_types {
  SPP_EXP_FUN auto F8(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto F16(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto F32(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto F64(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto F128(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S8(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S16(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S32(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S64(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S128(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto S256(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto SSize(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U8(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U16(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U32(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U64(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U128(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto U256(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto USize(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto CharType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto VoidType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto BooleanType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto StringViewType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto NeverType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto CopyType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto DropType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ThreadSafeType(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ArrayType(
    std::size_t pos, Shared<TypeAst> elem_type,
    Unique<ExpressionAst> &&size) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ViewU8Type(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto VariantType(
    std::size_t pos, Vec<Shared<TypeAst>> &&inner_types) -> Shared<TypeAst>;

  SPP_EXP_FUN auto TupleType(
    std::size_t pos, Vec<Shared<TypeAst>> &&inner_types) -> Shared<TypeAst>;

  SPP_EXP_FUN auto TryType(
    std::size_t pos, Shared<TypeAst> output_type,
    Shared<TypeAst> residual_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto FutureType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ViewType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto SomeType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto None(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto GenDone(
    std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto PtrType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto NonNullType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  /// "std::mem::raw_buf::RawBuf[inner]": the one holder of a "NonNull" whose
  /// zeroed value (null, capacity 0) is valid.
  SPP_EXP_FUN auto RawBufType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  /// "std::threading::atomic::Atom[inner]": the one std type written through a
  /// "&" borrow of itself ("store", the "fetch_*" methods take "&self").
  SPP_EXP_FUN auto AtomType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  /// "std::dynamic::Dyn[inner]", which "dyn inner" is written as: a value of
  /// some type extending "inner", known only at run time.
  SPP_EXP_FUN auto DynType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  /// The "SizedInteger" template, with no arguments (the types "S8".."U256" are
  /// made from).
  SPP_EXP_FUN auto SizedIntegerType(std::size_t pos) -> Shared<TypeAst>;

  /// The "SizedFloatingPoint" template, with no arguments (the types "F8"..
  /// "F128" are made from).
  SPP_EXP_FUN auto SizedFloatType(std::size_t pos) -> Shared<TypeAst>;

  /// The "Generated" template, with no arguments ("send"'s return type).
  SPP_EXP_FUN auto GeneratedType(std::size_t pos) -> Shared<TypeAst>;

  SPP_EXP_FUN auto GenType(
    std::size_t pos, Shared<TypeAst> yield_type,
    Shared<TypeAst> send_type = nullptr) -> Shared<TypeAst>;

  SPP_EXP_FUN auto GenOnceType(
    std::size_t pos, Shared<TypeAst> yield_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto IndexMutType(
    std::size_t pos, Shared<TypeAst> elem_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto IndexRefType(
    std::size_t pos, Shared<TypeAst> elem_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto SliceMutType(
    std::size_t pos, Shared<TypeAst> elem_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto SliceRefType(
    std::size_t pos, Shared<TypeAst> elem_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto FunRefType(
    std::size_t pos, Shared<TypeAst> param_types,
    Shared<TypeAst> ret_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto FunMutType(
    std::size_t pos, Shared<TypeAst> param_types,
    Shared<TypeAst> ret_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto FunMovType(
    std::size_t pos, Shared<TypeAst> param_types,
    Shared<TypeAst> ret_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto FunTypeFor(
    std::size_t pos, std::uint8_t strongest_rank, Shared<TypeAst> param_types,
    Shared<TypeAst> ret_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ForwardRefType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto ForwardMutType(
    std::size_t pos, Shared<TypeAst> inner_type) -> Shared<TypeAst>;

  SPP_EXP_FUN auto SelfType(std::size_t pos) -> Shared<TypeAst>;
}
