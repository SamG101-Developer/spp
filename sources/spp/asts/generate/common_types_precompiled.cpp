module spp.asts.generate.common_types_precompiled;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.utils.ast_utils;

// Defined here, not inline in the interface: MSVC emits no definition
// for an exported inline variable with a dynamic initialiser.
spp::Map<spp::asts::TypeAst const*, spp::Pair<spp::Shared<spp::asts::TypeAst const>, spp::analyse::scopes::TypeSymbol*>>
spp::asts::generate::common_types_precompiled::TEMPLATE_SYMBOLS;

namespace spp::asts::generate::common_types_precompiled {
  /// "fresh" recording what "like", its precompiled constant,
  /// records.
  static auto StampedLike(
    spp::Shared<spp::asts::TypeAst> fresh,
    spp::asts::TypeAst const &like)
    -> spp::Shared<spp::asts::TypeAst>;
}

auto spp::asts::generate::common_types_precompiled::StampedLike(
  spp::Shared<spp::asts::TypeAst> fresh,
  spp::asts::TypeAst const &like)
  -> spp::Shared<spp::asts::TypeAst> {
  // Create a new type ast instance, but make the stamped
  // identity that of a precompiled type.
  fresh->LastTypePart()->StampTypeId(like.LastTypePart()->StampedTypeId());
  return fresh;
}

auto spp::asts::generate::common_types_precompiled::ClearTypes() -> void {
  GEN = nullptr;
  GEN_ONCE = nullptr;
  INDEX_REF = nullptr;
  INDEX_MUT = nullptr;
  SLICE_REF = nullptr;
  SLICE_MUT = nullptr;
  FUN_MOV = nullptr;
  FUN_MUT = nullptr;
  FUN_REF = nullptr;
  ARR = nullptr;
  TUP = nullptr;
  VAR = nullptr;
  TRY = nullptr;
  FUT = nullptr;
  BOOL = nullptr;
  VOID = nullptr;
  NEVER = nullptr;
  COPY = nullptr;
  DROP = nullptr;
  THREAD_SAFE = nullptr;
  FWD_MUT = nullptr;
  FWD_REF = nullptr;
  NON_NULL = nullptr;
  RAW_BUF = nullptr;
  ATOM = nullptr;
  DYN = nullptr;
  PTR = nullptr;
  SIZED_INTEGER = nullptr;
  SIZED_FLOAT = nullptr;
  GENERATED = nullptr;
  S8 = nullptr;
  S16 = nullptr;
  S32 = nullptr;
  S64 = nullptr;
  S128 = nullptr;
  S256 = nullptr;
  SSIZE = nullptr;
  U8 = nullptr;
  U16 = nullptr;
  U32 = nullptr;
  U64 = nullptr;
  U128 = nullptr;
  U256 = nullptr;
  USIZE = nullptr;
  F8 = nullptr;
  F16 = nullptr;
  F32 = nullptr;
  F64 = nullptr;
  F128 = nullptr;
  CHAR = nullptr;
  STR_VIEW = nullptr;
  VIEW = nullptr;
  SELF_TYPE = nullptr;
  SELF_VAR = nullptr;
  TEMPLATE_SYMBOLS.clear();
}

auto spp::asts::generate::common_types_precompiled::InitTypes() -> void {
  TEMPLATE_SYMBOLS.clear();
  GEN = common_types::GenType(0, common_types::VoidType(0), common_types::VoidType(0))->WithoutGns();
  GEN_ONCE = common_types::GenOnceType(0, common_types::VoidType(0))->WithoutGns();
  INDEX_MUT = common_types::IndexMutType(0, common_types::VoidType(0))->WithoutGns();
  INDEX_REF = common_types::IndexRefType(0, common_types::VoidType(0))->WithoutGns();
  SLICE_MUT = common_types::SliceMutType(0, common_types::VoidType(0))->WithoutGns();
  SLICE_REF = common_types::SliceRefType(0, common_types::VoidType(0))->WithoutGns();
  FUN_MOV = common_types::FunMovType(0, common_types::TupleType(0, {}), common_types::VoidType(0))->WithoutGns();
  FUN_MUT = common_types::FunMutType(0, common_types::TupleType(0, {}), common_types::VoidType(0))->WithoutGns();
  FUN_REF = common_types::FunRefType(0, common_types::TupleType(0, {}), common_types::VoidType(0))->WithoutGns();
  ARR = common_types::ArrayType(0, common_types::VoidType(0), AstClone(common_types::USize(0)))->WithoutGns();
  TUP = common_types::TupleType(0, {})->WithoutGns();
  VAR = common_types::VariantType(0, {})->WithoutGns();
  TRY = common_types::TryType(0, common_types::VoidType(0), common_types::VoidType(0))->WithoutGns();
  FUT = common_types::FutureType(0, common_types::VoidType(0))->WithoutGns();
  BOOL = common_types::BooleanType(0)->WithoutGns();
  VOID = common_types::VoidType(0)->WithoutGns();
  NEVER = common_types::NeverType(0)->WithoutGns();
  COPY = common_types::CopyType(0)->WithoutGns();
  DROP = common_types::DropType(0)->WithoutGns();
  THREAD_SAFE = common_types::ThreadSafeType(0)->WithoutGns();
  FWD_MUT = common_types::ForwardMutType(0, common_types::VoidType(0))->WithoutGns();
  FWD_REF = common_types::ForwardRefType(0, common_types::VoidType(0))->WithoutGns();
  NON_NULL = common_types::NonNullType(0, common_types::VoidType(0))->WithoutGns();
  RAW_BUF = common_types::RawBufType(0, common_types::VoidType(0))->WithoutGns();
  ATOM = common_types::AtomType(0, common_types::VoidType(0))->WithoutGns();
  DYN = common_types::DynType(0, common_types::VoidType(0))->WithoutGns();
  PTR = common_types::PtrType(0, common_types::VoidType(0))->WithoutGns();
  SIZED_INTEGER = common_types::SizedIntegerType(0);
  SIZED_FLOAT = common_types::SizedFloatType(0);
  GENERATED = common_types::GeneratedType(0);
  S8 = common_types::S8(0);
  S16 = common_types::S16(0);
  S32 = common_types::S32(0);
  S64 = common_types::S64(0);
  S128 = common_types::S128(0);
  S256 = common_types::S256(0);
  SSIZE = common_types::SSize(0);
  U8 = common_types::U8(0);
  U16 = common_types::U16(0);
  U32 = common_types::U32(0);
  U64 = common_types::U64(0);
  U128 = common_types::U128(0);
  U256 = common_types::U256(0);
  USIZE = common_types::USize(0);
  F8 = common_types::F8(0);
  F16 = common_types::F16(0);
  F32 = common_types::F32(0);
  F64 = common_types::F64(0);
  F128 = common_types::F128(0);
  CHAR = common_types::CharType(0);
  STR_VIEW = common_types::StringViewType(0)->WithoutGns();
  VIEW = common_types::ViewType(0, common_types::VoidType(0))->WithoutGns();
  SELF_TYPE = common_types::SelfType(0)->WithoutGns();
  SELF_VAR = MakeShared<IdentifierAst>(0, "self");
}

auto spp::asts::generate::common_types_precompiled::BoolAt(
  const std::size_t pos) -> Shared<TypeAst> {
  return StampedLike(common_types::BooleanType(pos), *BOOL);
}

auto spp::asts::generate::common_types_precompiled::VoidAt(
  const std::size_t pos) -> Shared<TypeAst> {
  return StampedLike(common_types::VoidType(pos), *VOID);
}

auto spp::asts::generate::common_types_precompiled::NeverAt(
  const std::size_t pos) -> Shared<TypeAst> {
  return StampedLike(common_types::NeverType(pos), *NEVER);
}

auto spp::asts::generate::common_types_precompiled::StrViewAt(
  const std::size_t pos) -> Shared<TypeAst> {
  return StampedLike(common_types::StringViewType(pos), *STR_VIEW);
}
