module;
#include <spp/macros.hpp>

module spp.codegen.llvm_abi;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.function_prototype_ast;
import spp.codegen.llvm_abi_signature;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_size;
import spp.codegen.llvm_target;
import spp.codegen.llvm_type;
import spp.utils.types;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);

namespace spp::codegen {
  namespace {
    /// The S++ convention: fields re-ordered to minimise padding,
    /// and parameters and returns passed as their LLVM values are.
    class SppAbiImpl final : public Abi {
    public:
      auto Name() const -> StrView override { return "spp"; }
      auto IsForeign() const -> bool override { return false; }

      // Like Rust's: the widest alignment first, then the largest,
      // which minimises the padding between them.
      auto FieldOrder(Vec<Layout> const &fields) const -> Vec<std::size_t> override {
        auto order = genex::views::iota(0uz, fields.size()) | genex::to<Vec>();
        order |= genex::actions::stable_sort([&](const auto a, const auto b) {
          return fields[a].Align != fields[b].Align
            ? fields[a].Align > fields[b].Align
            : fields[a].Size > fields[b].Size;
        });
        return order;
      }

      auto SignatureOf(
        Vec<AbiValue> const &params, AbiValue const &ret,
        llvm::Module const &) const -> AbiSignature override {
        const auto direct = [](AbiValue const &value) { return AbiPass{.Value = value.Type, .Declared = value.Type}; };
        return {.Ret = direct(ret), .Params = params | genex::views::transform(direct) | genex::to<Vec>()};
      }
    };
  }

  static constexpr auto kSppAbi = SppAbiImpl();

  /// A scalar in a C struct, however deeply nested, and where.
  struct CLeaf {
    llvm::Type *Type;
    std::uint64_t Offset;
  };

  /// The argument (or return) registers a call has left.
  struct CRegs {
    unsigned Ints;
    unsigned Floats;
  };

  /// A C struct to be passed or returned: its scalars, its size and alignment
  /// in bytes.
  struct CStruct {
    llvm::Type *Type;
    Vec<CLeaf> Leaves;
    std::uint64_t Size;
    std::uint64_t Align;
  };

  /// Append the scalars of @p type, which starts at @p offset, to @p leaves.
  static auto CollectLeaves(
    llvm::Type *type, std::uint64_t offset, llvm::DataLayout const &dl, Vec<CLeaf> &leaves) -> void;

  /// The float type all of @p st is made of, at most @p most of them ("a
  /// homogeneous float aggregate"), or null.
  static auto AlikeFloats(CStruct const &st, std::size_t most) -> llvm::Type*;

  /// The type holding @p size bytes of @p st from @p begin in one integer
  /// register: a pointer if that is what they are, so LLVM can read it as one.
  static auto IntWord(CStruct const &st, std::uint64_t begin, std::uint64_t size) -> llvm::Type*;

  /// @p st as whole integer registers of @p word bytes, the last the full width
  /// too: one, or an array, which LLVM keeps together.
  static auto IntWords(CStruct const &st, std::uint64_t word) -> llvm::Type*;

  /// The passes a rule answers with.
  static auto Coerced(CStruct const &st, llvm::Type *declared, bool in_reg = false) -> AbiPass;
  static auto InMemory(CStruct const &st, AbiPass::Kind how) -> AbiPass;

  /// Each target's rule for a C struct, as an argument with @p regs left, which
  /// it takes from, or a return ("is_ret").
  static auto PassX86SysV(CStruct const &st, bool is_ret, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass;
  static auto PassWin64(CStruct const &st) -> AbiPass;
  static auto PassAArch64(CStruct const &st) -> AbiPass;
  static auto PassArm(CStruct const &st, bool is_ret, bool hard_float) -> AbiPass;
  static auto PassRiscV(CStruct const &st, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass;
  static auto PassPpc64(CStruct const &st, bool is_ret, bool elf_v2) -> AbiPass;
  static auto PassS390x(CStruct const &st, bool is_ret) -> AbiPass;
  static auto PassMips64(CStruct const &st, bool is_ret, llvm::DataLayout const &dl) -> AbiPass;
  static auto PassHexagon(CStruct const &st, bool is_ret) -> AbiPass;

  /// The rule of the target being compiled for.
  static auto PassCStruct(CStruct const &st, bool is_ret, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass;

  /// Take the registers a scalar of @p type goes in from @p regs.
  static auto TakeScalar(llvm::Type const *type, CRegs &regs) -> void;

  /// A slot big and aligned enough for both @p type and @p other.
  static auto SlotFor(llvm::Type *type, llvm::Type *other, LlvmCtx const &ctx) -> llvm::AllocaInst*;

  /// Whether the target's C convention extends an integer of
  /// @p type (signed if @p is_signed) to the register it is
  /// passed or returned in, and how; "None" for no integer or no
  /// need. Every target extends "char", "short" and "bool"; 64-bit
  /// PowerPC, s390x and SPARC extend "int" by its signedness, and
  /// RISC-V, LoongArch and MIPS sign-extend it either way. A
  /// caller that leaves the upper half as it was hands a callee
  /// that reads the whole register a wrong value.
  static auto CExtendOf(llvm::Type const *type, const bool is_signed) -> llvm::Attribute::AttrKind;

  namespace {
    /// The target's C convention: fields in declaration order; a struct
    /// passed and returned by the target's rule ("PassCStruct", checked by
    /// "check-ffi-abi.sh" against its C compiler); a small integer extended
    /// to its register.
    class CAbiImpl final : public Abi {
    public:
      auto Name() const -> StrView override { return "C"; }
      auto IsForeign() const -> bool override { return true; }

      auto FieldOrder(Vec<Layout> const &fields) const -> Vec<std::size_t> override {
        return genex::views::iota(0uz, fields.size()) | genex::to<Vec>();
      }

      auto SignatureOf(
        Vec<AbiValue> const &params, AbiValue const &ret,
        llvm::Module const &llvm_mod) const -> AbiSignature override {
        const auto &dl = llvm_mod.getDataLayout();
        const auto pass = [&](AbiValue const &value, const bool is_ret, CRegs &regs) -> AbiPass {
          auto leaves = Vec<CLeaf>();
          if (value.Type->isSized()) { CollectLeaves(value.Type, 0, dl, leaves); }

          // A scalar, or a class standing for the one inside it.
          if (not value.Type->isAggregateType() or value.IsTransparent or leaves.empty()) {
            const auto wrapped = value.Type->isAggregateType() and leaves.size() == 1;
            const auto type = wrapped ? leaves.front().Type : value.Type;
            TakeScalar(type, regs);
            return {
              .How = wrapped ? AbiPass::Kind::Unwrap : AbiPass::Kind::Direct, .Value = value.Type, .Declared = type,
              .Extend = CExtendOf(type, value.IsSigned)};
          }
          const auto st = CStruct{
            .Type = value.Type, .Leaves = std::move(leaves), .Size = dl.getTypeAllocSize(value.Type).getFixedValue(),
            .Align = dl.getABITypeAlign(value.Type).value()};
          return PassCStruct(st, is_ret, regs, dl);
        };

        // The registers the two targets that count them have: six and eight
        // on x86-64, eight and eight on RISC-V and LoongArch, and two of each
        // for their returns.
        const auto x86_64 = TargetTriple().getArch() == llvm::Triple::x86_64;
        auto ret_regs = CRegs{.Ints = 2, .Floats = 2};
        auto regs = CRegs{.Ints = x86_64 ? 6u : 8u, .Floats = 8};

        auto signature = AbiSignature{.Ret = pass(ret, true, ret_regs), .Params = {}};
        if (signature.ReturnsThroughPointer()) { regs.Ints -= 1; }
        signature.Params = params
          | genex::views::transform([&](auto const &param) { return pass(param, false, regs); })
          | genex::to<Vec>();
        return signature;
      }
    };
  }

  static constexpr auto kCAbi = CAbiImpl();

  /// Every convention "!conv" can name.
  static constexpr auto kAbis = std::to_array<Abi const*>({&kSppAbi, &kCAbi});
}

auto spp::codegen::CollectLeaves(
  llvm::Type *const type, const std::uint64_t offset, llvm::DataLayout const &dl, Vec<CLeaf> &leaves) -> void {
  // A "Void" field is an empty struct, so it gives none.
  if (const auto st = llvm::dyn_cast<llvm::StructType>(type)) {
    const auto layout = dl.getStructLayout(st);
    for (auto i = 0u; i < st->getNumElements(); ++i) {
      CollectLeaves(st->getElementType(i), offset + layout->getElementOffset(i).getFixedValue(), dl, leaves);
    }
  }
  else if (const auto arr = llvm::dyn_cast<llvm::ArrayType>(type)) {
    const auto step = dl.getTypeAllocSize(arr->getElementType()).getFixedValue();
    for (auto i = 0uz; i < arr->getNumElements(); ++i) {
      CollectLeaves(arr->getElementType(), offset + i * step, dl, leaves);
    }
  }
  else { leaves.emplace_back(type, offset); }
}

auto spp::codegen::AlikeFloats(CStruct const &st, const std::size_t most) -> llvm::Type* {
  const auto type = st.Leaves.front().Type;
  const auto alike = genex::all_of(st.Leaves, [&](auto const &leaf) { return leaf.Type == type; });
  return type->isFloatingPointTy() and alike and st.Leaves.size() <= most ? type : nullptr;
}

auto spp::codegen::IntWord(
  CStruct const &st, const std::uint64_t begin, const std::uint64_t size) -> llvm::Type* {
  const auto at = genex::find_if(st.Leaves, [&](auto const &leaf) { return leaf.Offset == begin; });
  const auto is_ptr = at != st.Leaves.end() and at->Type->isPointerTy()
    and (at + 1 == st.Leaves.end() or (at + 1)->Offset >= begin + size);
  return is_ptr ? at->Type : llvm::IntegerType::get(st.Type->getContext(), static_cast<unsigned>(size * 8));
}

auto spp::codegen::IntWords(CStruct const &st, const std::uint64_t word) -> llvm::Type* {
  if (st.Size <= word) { return IntWord(st, 0, word); }
  const auto type = llvm::IntegerType::get(st.Type->getContext(), static_cast<unsigned>(word * 8));
  return llvm::ArrayType::get(type, (st.Size + word - 1) / word);
}

auto spp::codegen::Coerced(CStruct const &st, llvm::Type *const declared, const bool in_reg) -> AbiPass {
  return {.How = AbiPass::Kind::Coerce, .Value = st.Type, .Declared = declared, .InReg = in_reg};
}

auto spp::codegen::InMemory(CStruct const &st, const AbiPass::Kind how) -> AbiPass {
  return {.How = how, .Value = st.Type, .Declared = llvm::PointerType::get(st.Type->getContext(), 0)};
}

auto spp::codegen::PassX86SysV(
  CStruct const &st, const bool is_ret, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass {
  // Two registers at most, each eight bytes of the struct: a float one if
  // floats are all it holds. A 128-bit float fills one by itself.
  const auto memory = is_ret ? AbiPass::Kind::Indirect : AbiPass::Kind::ByVal;
  if (st.Size > 16) { return InMemory(st, memory); }
  auto need = CRegs{.Ints = 0, .Floats = 0};
  auto words = Vec<llvm::Type*>();
  if (st.Leaves.front().Type->isFP128Ty()) {
    need.Floats = 1;
    words.emplace_back(st.Leaves.front().Type);
  }
  else {
    for (auto begin = 0uz; begin < st.Size; begin += 8) {
      const auto size = std::min<std::uint64_t>(8, st.Size - begin);
      const auto floats = genex::all_of(st.Leaves, [&](auto const &leaf) {
        const auto end = leaf.Offset + dl.getTypeStoreSize(leaf.Type).getFixedValue();
        return leaf.Type->isFloatingPointTy() or end <= begin or leaf.Offset >= begin + size;
      });
      auto &llvm_ctx = st.Type->getContext();
      if (not floats) { words.emplace_back(IntWord(st, begin, size)); }
      else if (size <= 2) { words.emplace_back(llvm::Type::getHalfTy(llvm_ctx)); }
      else { words.emplace_back(size <= 4 ? llvm::Type::getFloatTy(llvm_ctx) : llvm::Type::getDoubleTy(llvm_ctx)); }
      (floats ? need.Floats : need.Ints) += 1;
    }
  }

  // All of it in registers, or none.
  if (need.Ints > regs.Ints or need.Floats > regs.Floats) { return InMemory(st, memory); }
  regs.Ints -= need.Ints;
  regs.Floats -= need.Floats;
  return Coerced(st, words.size() == 1 ? words.front() : llvm::StructType::get(st.Type->getContext(), words));
}

auto spp::codegen::PassWin64(CStruct const &st) -> AbiPass {
  if (not std::has_single_bit(st.Size) or st.Size > 8) { return InMemory(st, AbiPass::Kind::Indirect); }
  return Coerced(st, IntWord(st, 0, st.Size));
}

auto spp::codegen::PassAArch64(CStruct const &st) -> AbiPass {
  if (const auto type = AlikeFloats(st, 4); type != nullptr) {
    return Coerced(st, llvm::ArrayType::get(type, st.Leaves.size()));
  }
  if (st.Size > 16) { return InMemory(st, AbiPass::Kind::Indirect); }
  return Coerced(st, IntWords(st, st.Align == 16 ? 16 : 8));
}

auto spp::codegen::PassArm(CStruct const &st, const bool is_ret, const bool hard_float) -> AbiPass {
  if (const auto type = AlikeFloats(st, 4); hard_float and type != nullptr) {
    return Coerced(st, llvm::ArrayType::get(type, st.Leaves.size()));
  }
  if (is_ret and st.Size > 4) { return InMemory(st, AbiPass::Kind::Indirect); }
  if (st.Size > 64) { return InMemory(st, AbiPass::Kind::ByVal); }
  return Coerced(st, IntWords(st, st.Align > 4 ? 8 : 4));
}

auto spp::codegen::PassRiscV(CStruct const &st, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass {
  // One or two scalars with a float among them take a register each, of their
  // own kind, if there are enough.
  const auto bytes = [&](CLeaf const &leaf) { return dl.getTypeStoreSize(leaf.Type).getFixedValue(); };
  if (st.Leaves.size() <= 2 and genex::all_of(st.Leaves, [&](auto const &leaf) { return bytes(leaf) <= 8; })) {
    auto types = st.Leaves
      | genex::views::transform([&](auto const &leaf) {
        return leaf.Type->isFloatingPointTy() ? leaf.Type : IntWord(st, leaf.Offset, bytes(leaf));
      })
      | genex::to<Vec>();
    const auto floats = static_cast<unsigned>(
      genex::count_if(types, [](auto const *type) { return type->isFloatingPointTy(); }));
    const auto ints = static_cast<unsigned>(types.size()) - floats;
    if (floats > 0 and floats <= regs.Floats and ints <= regs.Ints) {
      regs.Floats -= floats;
      regs.Ints -= ints;
      return Coerced(st, types.size() == 1 ? types.front() : llvm::StructType::get(st.Type->getContext(), types));
    }
  }

  // The rest are integers, split between the last register and the stack if
  // it comes to that, or a pointer.
  if (st.Size > 16) {
    regs.Ints -= std::min(regs.Ints, 1u);
    return InMemory(st, AbiPass::Kind::Indirect);
  }
  regs.Ints -= std::min(regs.Ints, st.Size > 8 ? 2u : 1u);
  return Coerced(st, IntWords(st, st.Align == 16 ? 16 : 8));
}

auto spp::codegen::PassPpc64(CStruct const &st, const bool is_ret, const bool elf_v2) -> AbiPass {
  if (is_ret and not elf_v2) { return InMemory(st, AbiPass::Kind::Indirect); }
  if (const auto type = AlikeFloats(st, elf_v2 ? 8 : 1); type != nullptr) {
    return st.Leaves.size() == 1
      ? Coerced(st, type, not is_ret)
      : Coerced(st, llvm::ArrayType::get(type, st.Leaves.size()));
  }
  if (st.Size > (is_ret ? 16 : 64)) {
    return InMemory(st, is_ret ? AbiPass::Kind::Indirect : AbiPass::Kind::ByVal);
  }
  // Big-endian C right-justifies a small one, as an integer of its own size.
  if (st.Size <= 8) { return Coerced(st, IntWord(st, 0, st.Size)); }
  const auto words = IntWords(st, st.Align == 16 ? 16 : 8);
  if (not is_ret or st.Align == 16) { return Coerced(st, words); }
  const auto word = words->getArrayElementType();
  return Coerced(st, llvm::StructType::get(st.Type->getContext(), {word, word}));
}

auto spp::codegen::PassS390x(CStruct const &st, const bool is_ret) -> AbiPass {
  if (is_ret or not std::has_single_bit(st.Size) or st.Size > 8) { return InMemory(st, AbiPass::Kind::Indirect); }
  const auto type = AlikeFloats(st, 1);
  const auto in_float = type != nullptr and (type->isFloatTy() or type->isDoubleTy());
  return Coerced(st, in_float ? type : IntWord(st, 0, st.Size));
}

auto spp::codegen::PassMips64(
  CStruct const &st, const bool is_ret, llvm::DataLayout const &dl) -> AbiPass {
  if (genex::any_of(st.Leaves, [](auto const &leaf) { return leaf.Type->getPrimitiveSizeInBits() > 64; })) {
    return InMemory(st, AbiPass::Kind::Unsupported);
  }
  if (is_ret and st.Size > 16) { return InMemory(st, AbiPass::Kind::Indirect); }

  // Only the struct's own floats go in float registers, not those of a struct
  // or an array it holds.
  auto &llvm_ctx = st.Type->getContext();
  const auto fields = llvm::cast<llvm::StructType>(st.Type)->elements();
  const auto is_float = [](llvm::Type const *type) { return type->isFloatTy() or type->isDoubleTy(); };

  // One or two floats are returned so.
  if (is_ret and fields.size() <= 2 and genex::all_of(fields, is_float)) {
    return Coerced(st, llvm::StructType::get(llvm_ctx, fields), true);
  }

  // Eight bytes at a time in integer registers, but for an argument's doubles.
  auto doubles = Set<std::uint64_t>();
  const auto layout = dl.getStructLayout(llvm::cast<llvm::StructType>(st.Type));
  for (auto i = 0u; i < fields.size(); ++i) {
    if (not is_ret and fields[i]->isDoubleTy()) { doubles.insert(layout->getElementOffset(i).getFixedValue()); }
  }
  auto words = Vec<llvm::Type*>();
  for (auto begin = 0uz; begin < st.Size; begin += 8) {
    words.emplace_back(
      doubles.contains(begin)
        ? llvm::Type::getDoubleTy(llvm_ctx)
        : IntWord(st, begin, std::min<std::uint64_t>(8, st.Size - begin)));
  }

  // GCC reads a four byte argument as an "int", which it takes to be extended.
  // clang does not extend it.
  if (not is_ret and st.Size == 4) {
    auto pass = Coerced(st, words.front(), true);
    pass.Extend = llvm::Attribute::SExt;
    return pass;
  }
  return Coerced(st, llvm::StructType::get(llvm_ctx, words), true);
}

auto spp::codegen::PassHexagon(CStruct const &st, const bool is_ret) -> AbiPass {
  // One integer, floats too. One over four bytes goes in an aligned pair of
  // registers, so its fields cannot be passed a register each.
  if (st.Size > 8) { return InMemory(st, is_ret ? AbiPass::Kind::Indirect : AbiPass::Kind::ByVal); }
  return Coerced(st, IntWord(st, 0, std::bit_ceil(st.Size)));
}

auto spp::codegen::PassCStruct(
  CStruct const &st, const bool is_ret, CRegs &regs, llvm::DataLayout const &dl) -> AbiPass {
  const auto &triple = TargetTriple();
  const auto memory = is_ret ? AbiPass::Kind::Indirect : AbiPass::Kind::ByVal;
  switch (triple.getArch()) {
    case llvm::Triple::x86_64: return triple.isOSWindows() ? PassWin64(st) : PassX86SysV(st, is_ret, regs, dl);
    case llvm::Triple::aarch64:
    case llvm::Triple::aarch64_be: return PassAArch64(st);
    case llvm::Triple::arm: return PassArm(st, is_ret, triple.isHardFloatABI());
    case llvm::Triple::riscv64:
    case llvm::Triple::loongarch64: return PassRiscV(st, regs, dl);
    case llvm::Triple::ppc64: return PassPpc64(st, is_ret, triple.isPPC64ELFv2ABI());
    case llvm::Triple::ppc64le: return PassPpc64(st, is_ret, true);
    case llvm::Triple::systemz: return PassS390x(st, is_ret);
    case llvm::Triple::mips64el: return PassMips64(st, is_ret, dl);
    case llvm::Triple::hexagon: return PassHexagon(st, is_ret);

    // Every struct is in memory. MIPS splits a "byval" one between its
    // registers and the stack, as its C convention does.
    case llvm::Triple::x86:
    case llvm::Triple::ppc:
    case llvm::Triple::mips:
    case llvm::Triple::mipsel: return InMemory(st, memory);

    // GCC returns a small one in registers here, by a rule not checked.
    case llvm::Triple::m68k: return InMemory(st, is_ret ? AbiPass::Kind::Unsupported : memory);

    // No rule, but for what goes in a register a field on most targets: two
    // integers as wide as one ("CClosure"). One that wants an aligned pair
    // (Hexagon) needs a rule of its own.
    default: {
      const auto word = dl.getPointerSize();
      const auto words = st.Size <= 2 * word and genex::all_of(st.Leaves, [&](auto const &leaf) {
        return not leaf.Type->isFloatingPointTy() and dl.getTypeStoreSize(leaf.Type).getFixedValue() == word;
      });
      if (is_ret or not words) { return InMemory(st, AbiPass::Kind::Unsupported); }
      return {.How = AbiPass::Kind::Direct, .Value = st.Type, .Declared = st.Type};
    }
  }
}

auto spp::codegen::TakeScalar(llvm::Type const *type, CRegs &regs) -> void {
  if (type->isVoidTy()) { return; }
  const auto x86_64 = TargetTriple().getArch() == llvm::Triple::x86_64;
  const auto wide = type->isIntegerTy(128) or (type->isFP128Ty() and not x86_64);
  if (type->isFloatingPointTy() and not wide and regs.Floats > 0) { regs.Floats -= 1; }
  // A float finding no float register left goes on the stack on x86-64, in an
  // integer one on RISC-V. A wide integer needs both of its on x86-64.
  else if (type->isFloatingPointTy() and x86_64) { return; }
  else if (wide and x86_64 and regs.Ints < 2) { return; }
  else { regs.Ints -= std::min(regs.Ints, wide ? 2u : 1u); }
}

auto spp::codegen::SlotFor(
  llvm::Type *const type, llvm::Type *const other, LlvmCtx const &ctx) -> llvm::AllocaInst* {
  const auto &dl = ctx.Module->getDataLayout();
  const auto bigger = dl.getTypeAllocSize(other).getFixedValue() > dl.getTypeAllocSize(type).getFixedValue();
  const auto slot = LlvmEntryAlloca(bigger ? other : type, "cabi.slot", ctx);
  slot->setAlignment(std::max(dl.getABITypeAlign(type), dl.getABITypeAlign(other)));
  return slot;
}

auto spp::codegen::CExtendOf(llvm::Type const *type, const bool is_signed) -> llvm::Attribute::AttrKind {
  // As clang marks a C prototype's integers for each target.
  const auto integer = llvm::dyn_cast<llvm::IntegerType>(type);
  if (integer == nullptr) { return llvm::Attribute::None; }
  const auto by_sign = is_signed ? llvm::Attribute::SExt : llvm::Attribute::ZExt;
  const auto width = integer->getBitWidth();
  if (width == 1) { return llvm::Attribute::ZExt; }
  if (width < 32) { return by_sign; }
  if (width > 32) { return llvm::Attribute::None; }

  switch (TargetTriple().getArch()) {
    case llvm::Triple::ppc64:
    case llvm::Triple::ppc64le:
    case llvm::Triple::systemz:
    case llvm::Triple::sparcv9:
      return by_sign;
    case llvm::Triple::riscv64:
    case llvm::Triple::loongarch64:
    case llvm::Triple::mips:
    case llvm::Triple::mipsel:
    case llvm::Triple::mips64:
    case llvm::Triple::mips64el:
      return llvm::Attribute::SExt;
    default:
      return llvm::Attribute::None;
  }
}

auto spp::codegen::AddCExtends(
  llvm::FunctionCallee callee, const bool is_signed) -> void {
  const auto fn = llvm::dyn_cast<llvm::Function>(callee.getCallee());
  if (fn == nullptr) { return; }
  for (auto &arg : fn->args()) {
    const auto ext = CExtendOf(arg.getType(), is_signed);
    if (ext != llvm::Attribute::None and not arg.hasAttribute(ext)) { arg.addAttr(ext); }
  }
  if (const auto ext = CExtendOf(fn->getReturnType(), is_signed); ext != llvm::Attribute::None) {
    fn->addRetAttr(ext);
  }
}

namespace {
  /// The attributes "signature" asks of "target", its declaration or a call of
  /// it. LLVM reads some from the call alone: with "byval" missing there, it
  /// takes a tail call not to read the copy, and deletes the copy's stores.
  auto AddAttrsTo(
    auto &target, spp::codegen::AbiSignature const &signature,
    llvm::DataLayout const &dl, llvm::LLVMContext &llvm_ctx) -> void {
    using spp::codegen::AbiPass;
    const auto align_of = [&](llvm::Type *type) {
      return llvm::Attribute::getWithAlignment(llvm_ctx, dl.getABITypeAlign(type));
    };

    if (signature.ReturnsThroughPointer()) {
      target.addParamAttr(0, llvm::Attribute::getWithStructRetType(llvm_ctx, signature.Ret.Value));
      target.addParamAttr(0, align_of(signature.Ret.Value));
    }
    else {
      if (signature.Ret.Extend != llvm::Attribute::None) { target.addRetAttr(signature.Ret.Extend); }
      if (signature.Ret.InReg) { target.addRetAttr(llvm::Attribute::InReg); }
    }

    const auto first = signature.ReturnsThroughPointer() ? 1u : 0u;
    for (auto i = 0u; i < signature.Params.size(); ++i) {
      auto const &param = signature.Params[i];
      if (param.Extend != llvm::Attribute::None) { target.addParamAttr(first + i, param.Extend); }
      if (param.InReg) { target.addParamAttr(first + i, llvm::Attribute::InReg); }
      if (param.How != AbiPass::Kind::ByVal) { continue; }
      target.addParamAttr(first + i, llvm::Attribute::getWithByValType(llvm_ctx, param.Value));
      target.addParamAttr(first + i, align_of(param.Value));
    }
  }
}

auto spp::codegen::AddAbiAttrs(llvm::Function &fn, AbiSignature const &signature) -> void {
  AddAttrsTo(fn, signature, fn.getParent()->getDataLayout(), fn.getContext());

  // A struct read as integers brings its padding, which nothing wrote.
  const auto first = signature.ReturnsThroughPointer() ? 1u : 0u;
  for (auto i = 0u; i < signature.Params.size(); ++i) {
    if (signature.Params[i].How == AbiPass::Kind::Coerce) { fn.removeParamAttr(first + i, llvm::Attribute::NoUndef); }
  }
  if (signature.Ret.How == AbiPass::Kind::Coerce) { fn.removeRetAttr(llvm::Attribute::NoUndef); }
}

auto spp::codegen::EmitAbiCall(
  llvm::Value *const callee, AbiSignature const &signature,
  Vec<llvm::Value*> const &args, Vec<llvm::OperandBundleDef> const &bundles, LlvmCtx &ctx) -> llvm::Value* {
  using Kind = AbiPass::Kind;
  auto const &ret = signature.Ret;
  auto passed = Vec<llvm::Value*>();
  auto result_slot = static_cast<llvm::Value*>(nullptr);
  if (signature.ReturnsThroughPointer()) {
    result_slot = SlotFor(ret.Value, ret.Value, ctx);
    passed.emplace_back(result_slot);
  }

  // A value taking another form goes through a slot of this call's own: the
  // callee may write a copy it is given.
  for (auto const &[i, arg] : args | genex::views::enumerate) {
    auto const &param = signature.Params[i];
    if (param.How == Kind::Direct) {
      passed.emplace_back(arg);
      continue;
    }
    const auto slot = SlotFor(param.Value, param.Declared, ctx);
    ctx.Builder.CreateStore(arg, slot);
    const auto in_memory = param.How == Kind::ByVal or param.How == Kind::Indirect;
    passed.emplace_back(in_memory ? static_cast<llvm::Value*>(slot)
      : ctx.Builder.CreateLoad(param.Declared, slot, "cabi.arg"));
  }

  // A call returning "void" cannot be given a name (llvm forbids naming void values).
  const auto type = llvm::FunctionType::get(signature.ReturnType(), signature.ParamTypes(), false);
  const auto is_void = type->getReturnType()->isVoidTy();
  const auto call = ctx.Builder.CreateCall(type, callee, passed, bundles, is_void ? Str() : "call");
  AddAttrsTo(*call, signature, ctx.Module->getDataLayout(), *ctx.Context);
  if (result_slot != nullptr) { return ctx.Builder.CreateLoad(ret.Value, result_slot, "cabi.ret"); }
  if (is_void) { return nullptr; }
  if (ret.How == Kind::Direct) { return call; }
  const auto slot = SlotFor(ret.Value, ret.Declared, ctx);
  ctx.Builder.CreateStore(call, slot);
  return ctx.Builder.CreateLoad(ret.Value, slot, "cabi.ret");
}

SPP_MOD_BEGIN
auto spp::codegen::Abi::LayOutStruct(
  llvm::StructType &type, Vec<llvm::Type*> const &fields,
  LlvmTypeSymbolInfo &info, LlvmCtx const &ctx) const -> void {
  // A field with no size yet (a struct still being laid out further up, as a
  // recursive walk leaves it) measures as nothing. LLVM is never asked for its
  // layout: it would cache an empty one for good, which every size and offset
  // this module asks for later would then read.
  auto const &dl = ctx.Module->getDataLayout();
  const auto order = FieldOrder(fields
    | genex::views::transform([&](auto *const field) {
      return field->isSized()
        ? Layout{.Size = dl.getTypeAllocSize(field).getFixedValue(), .Align = dl.getABITypeAlign(field).value()}
        : Layout{.Size = 0, .Align = 0};
    })
    | genex::to<Vec>());

  // Record where each declared field ended up, so that codegen can map a
  // declaration index to its physical one. Every field is laid out, a "Void"
  // one ("{}") too: it takes no storage, and keeps every index in the map.
  auto body = Vec<llvm::Type*>();
  body.reserve(order.size());
  info.FieldIndexMap.clear();
  for (const auto declared : order) {
    info.FieldIndexMap[declared] = body.size();
    body.emplace_back(fields[declared]);
  }
  if (type.isOpaque()) { type.setBody(body, false); }
}
SPP_MOD_END

auto spp::codegen::FindAbi(
  const StrView name)
  -> Abi const* {
  const auto it = genex::find_if(kAbis, [&](auto const *abi) { return abi->Name() == name; });
  return it != kAbis.end() ? *it : nullptr;
}

auto spp::codegen::AbiNames(
  const Opt<bool> foreign)
  -> Vec<Str> {
  return kAbis
    | genex::views::filter([&](auto const *abi) { return not foreign.has_value() or abi->IsForeign() == *foreign; })
    | genex::views::transform([](auto const *abi) { return Str(abi->Name()); })
    | genex::to<Vec>();
}

auto spp::codegen::GetSppAbi()
  -> Abi const& {
  return kSppAbi;
}

auto spp::codegen::GetCAbi()
  -> Abi const& {
  return kCAbi;
}

auto spp::codegen::AbiOf(
  analyse::scopes::TypeSymbol const &cls)
  -> Abi const& {
  // Read from the template, for an instance: one can be made before the
  // template's annotations are read.
  for (auto const *s = &cls; s != nullptr; s = s->DerivesFromSymbol.get()) {
    if (s->Markers.DeclaredAbi != nullptr) { return *s->Markers.DeclaredAbi; }
  }
  return GetSppAbi();
}

auto spp::codegen::AbiOf(
  asts::FunctionPrototypeAst const &fn)
  -> Abi const& {
  return fn.DeclaredAbi != nullptr ? *fn.DeclaredAbi : GetSppAbi();
}

auto spp::codegen::IsTransparent(analyse::scopes::TypeSymbol const &cls) -> bool {
  // Read from the template, for an instance, as "AbiOf" does.
  for (auto const *s = &cls; s != nullptr; s = s->DerivesFromSymbol.get()) {
    if (s->Markers.Transparent) { return true; }
  }
  return false;
}

auto spp::codegen::IsTransparent(TypeRef const &ref) -> bool {
  return not ref.IsBorrowed() and ref.KindSymbol() != nullptr and IsTransparent(*ref.Symbol->AsBound());
}

auto spp::codegen::CTypeProblem(
  TypeRef const &ref, const bool is_field, ScopeManager const &sm, LlvmCtx const &ctx) -> Opt<StrView> {
  namespace type_predicates = analyse::utils::type_predicates;
  auto const &scope = *sm.CurrentScope;

  // A borrow is a pointer, whatever to. A generator lowers to one, and a
  // closure or variant to a struct, but C holds none of them.
  if (ref.IsBorrowed()) { return Nullopt; }
  if (type_predicates::IsTypeVoid(ref, scope) or ref.IsNever) { return Nullopt; }
  if (type_predicates::IsTypeGenerator(ref, scope)) { return "a generator"; }
  if (type_predicates::IsTypeFunction(ref, scope)) { return "a function"; }
  if (type_predicates::IsTypeVariant(ref, scope)) { return "a variant"; }
  if (type_predicates::IsTypeArray(ref, scope)) {
    if (not is_field) { return "an array"; }
    return CTypeProblem(ref.Symbol->AsBound()->TypeArgRefs().front(), true, sm, ctx);
  }

  const auto type = GetLlvmTypeOf(ref, ctx);
  if (type == nullptr or not type->isAggregateType()) { return Nullopt; }

  // A tuple is laid out the C way, and a class only if its convention
  // is a foreign one. Either way its own fields have to be ones C can
  // hold too.
  auto const &sym = *ref.Symbol->AsBound();
  const auto is_tuple = type_predicates::IsTypeTuple(ref, scope);
  if (not is_tuple and not AbiOf(sym).IsForeign()) { return "a class laid out the s++ way"; }
  const auto fields = is_tuple
    ? sym.TypeArgRefs()
    : analyse::utils::type_members::GetAllAttrs(sym)
      | genex::views::transform([](auto const &attr) { return spp::get<1>(attr); })
      | genex::to<Vec>();
  for (auto const &field : fields) {
    if (const auto what = CTypeProblem(field, true, sm, ctx); what.has_value()) { return what; }
  }
  return Nullopt;
}
