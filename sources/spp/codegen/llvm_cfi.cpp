module;
#include <spp/macros.hpp>

module spp.codegen.llvm_cfi;
import spp.analyse.scopes.symbols;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_support;
import spp.codegen.llvm_target;
import spp.utils.features;
import spp.utils.ice;
import spp.utils.strings;
import spp.utils.types;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeRef);

namespace spp::codegen {
  /// The control-flow-integrity type a function is called as ("StampCfiFn").
  static constexpr char kCfiMd[] = "spp.cfi";

  /// A coroutine's resume and destroy types, which the functions its lowering
  /// splits it into keep ("StampCfiCoroutine").
  static constexpr char kCfiCoroMd[] = "spp.cfi.coro";

  /// Metadata holding "types", each as an "i32".
  static auto CfiMd(llvm::LLVMContext &ctx, const std::initializer_list<std::uint32_t> types) -> llvm::MDNode*;

  /// The control-flow-integrity type of one of a generator's two
  /// functions ("FindGenSup").
  static auto CfiGenType(
    TypeRef const &gen_sup, const CoroEdge edge) -> std::uint32_t;

  /// The control-flow-integrity type of a closure's capture
  /// destructor ("void(ptr env)"), which every closure shares.
  static auto CfiClosureEnvDropType() -> std::uint32_t;

  /// The control-flow-integrity type of a "GenOnce" continuation ("void(ptr
  /// buffer, i1 unwind)"), which every one shares.
  static auto CfiOnceType() -> std::uint32_t;

  /// The control-flow-integrity type of a vtable slot's function, by the
  /// receiver-erased signature of the method it holds.
  static auto CfiDynSlotType(StrView signature) -> std::uint32_t;

  /// The "kcfi" operand bundle checking for "type"; none when
  /// the feature is off.
  static auto KcfiBundles(
    const std::uint32_t type, LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef>;

  /// The type operand "i" of a control-flow-integrity record
  /// holds.
  static auto CfiTypeAt(llvm::MDNode const &md, const unsigned i) -> llvm::ConstantInt*;

  /// Give every function in "llvm_mod" with a control-flow record
  /// its "kcfi_type": the type it is called as. The functions a
  /// coroutine is split into share its record, and are told apart
  /// by the suffix the split names them with: the frame's resume
  /// slot holds ".resume", and its destroy slot ".destroy", or
  /// ".cleanup" when the frame was not allocated. A ramp has no
  /// suffix and is left untyped: it is only ever called directly.
  static auto TypeCfiFunctions(llvm::Module &llvm_mod) -> void;
}

auto spp::codegen::CfiMd(llvm::LLVMContext &ctx, const std::initializer_list<std::uint32_t> types) -> llvm::MDNode* {
  auto ops = spp::Vec<llvm::Metadata*>();
  const auto i32 = llvm::Type::getInt32Ty(ctx);
  for (const auto t : types) {
    ops.emplace_back(llvm::ConstantAsMetadata::get(llvm::ConstantInt::get(i32, t)));
  }
  return llvm::MDNode::get(ctx, ops);
}

auto spp::codegen::CfiGenType(
  TypeRef const &gen_sup, const CoroEdge edge) -> std::uint32_t {
  const auto which = edge == CoroEdge::Destroy ? "destroy " : "resume ";
  return utils::strings::Fnv1a32(which + mangle::MangleTypeName(*gen_sup.Symbol));
}

auto spp::codegen::CfiClosureEnvDropType() -> std::uint32_t {
  return utils::strings::Fnv1a32("closure env drop");
}

auto spp::codegen::CfiOnceType() -> std::uint32_t {
  return utils::strings::Fnv1a32("once continuation");
}

auto spp::codegen::CfiDynSlotType(const StrView signature) -> std::uint32_t {
  // Prefixed apart from any function type ("fn ...").
  return utils::strings::Fnv1a32("dyn " + Str(signature));
}

auto spp::codegen::KcfiBundles(
  const std::uint32_t type, LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  if (not utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenCfi)) { return {}; }
  auto bundles = Vec<llvm::OperandBundleDef>();
  bundles.emplace_back(
    "kcfi", Vec<llvm::Value*>{
      llvm::ConstantInt::get(llvm::Type::getInt32Ty(*ctx.Context), type)
    });
  return bundles;
}

auto spp::codegen::CfiTypeAt(llvm::MDNode const &md, const unsigned i) -> llvm::ConstantInt* {
  return llvm::mdconst::extract<llvm::ConstantInt>(md.getOperand(i));
}

auto spp::codegen::TypeCfiFunctions(llvm::Module &llvm_mod) -> void {
  auto &ctx = llvm_mod.getContext();
  for (auto &fn : llvm_mod) {
    // A coroutine's split parts are clones of its ramp, carrying the ramp's metadata too: a ramp called through a
    // "dyn" slot or a function type has "kCfiMd", which is the ramp's type, not its parts'. So a part is typed by its
    // edge first.
    auto type = static_cast<llvm::ConstantInt*>(nullptr);
    // The edge is read off the name's end only, past its hash ("$h" and 16
    // hex digits): the readable part before it spells comp values as
    // written ('f["a.resume.b"]'). A "GenOnce" continuation is
    // "<ramp>.resume.0".
    const auto name = fn.getName();
    const auto hash_at = name.rfind("$h");
    auto edge = hash_at == llvm::StringRef::npos ? name : name.substr(hash_at);
    if (const auto dot = edge.rfind('.'); dot != llvm::StringRef::npos and dot + 1 < edge.size()
      and edge.substr(dot + 1).find_first_not_of("0123456789") == llvm::StringRef::npos) {
      edge = edge.take_front(dot);
    }
    const auto coro = fn.getMetadata(kCfiCoroMd);
    if (coro != nullptr and edge.ends_with(".resume")) { type = CfiTypeAt(*coro, 0); }
    else if (coro != nullptr and (edge.ends_with(".destroy") or edge.ends_with(".cleanup"))) {
      type = CfiTypeAt(*coro, 1);
    }
    else if (const auto md = fn.getMetadata(kCfiMd)) { type = CfiTypeAt(*md, 0); }
    if (type != nullptr) {
      fn.setMetadata(llvm::LLVMContext::MD_kcfi_type, llvm::MDNode::get(ctx, llvm::ConstantAsMetadata::get(type)));
    }
  }
}

/// [CHECKED]
auto spp::codegen::CfiFnType(
  TypeRef const &fn_sup) -> std::uint32_t {
  // Get the "Args" tuple type, the "Out" return type,
  // mangled and hashed for CFI.
  const auto args = fn_sup.Symbol->TypeArgRef("Args");
  const auto out = fn_sup.Symbol->TypeArgRef("Out");
  return utils::strings::Fnv1a32(
    "fn " + mangle::MangleTypeName(*args.Symbol) +
    " -> " + mangle::MangleTypeName(*out.Symbol));
}

/// [CHECKED]
auto spp::codegen::StampCfiFn(
  llvm::Function &fn, TypeRef const &fn_sup) -> void {
  // Stamp the CFI hashed type ("CfiFnType") onto the function
  // in its metadata, for later retrieval.
  fn.setMetadata(kCfiMd, CfiMd(fn.getContext(), {CfiFnType(fn_sup)}));
}

/// [CHECKED]
auto spp::codegen::StampCfiCoroutine(
  llvm::Function &ramp, TypeRef const &gen_sup) -> void {
  // Stamp the CFI hashed type ("CfiGenType") onto the function
  // in its metadata, for later retrieval.
  const auto resume = CfiGenType(gen_sup, CoroEdge::Resume);
  const auto destroy = CfiGenType(gen_sup, CoroEdge::Destroy);
  ramp.setMetadata(kCfiCoroMd, CfiMd(ramp.getContext(), {resume, destroy}));
}

auto spp::codegen::CfiFnCallBundles(
  TypeRef const &fn_sup,
  LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  return KcfiBundles(CfiFnType(fn_sup), ctx);
}

auto spp::codegen::CfiGenCallBundles(
  TypeRef const &gen_sup, const CoroEdge edge,
  LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  return KcfiBundles(CfiGenType(gen_sup, edge), ctx);
}

auto spp::codegen::StampCfiDynSlot(
  llvm::Function &fn, const StrView signature) -> void {
  // A slot's function is called with its receiver erased, so it is typed by that signature.
  fn.setMetadata(kCfiMd, CfiMd(fn.getContext(), {CfiDynSlotType(signature)}));
}

auto spp::codegen::CfiDynCallBundles(
  const StrView signature, LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  return KcfiBundles(CfiDynSlotType(signature), ctx);
}

auto spp::codegen::StampCfiOnce(
  llvm::Function &ramp) -> void {
  // A ramp has no destroy part: both edges are the continuation.
  ramp.setMetadata(kCfiCoroMd, CfiMd(ramp.getContext(), {CfiOnceType(), CfiOnceType()}));
}

auto spp::codegen::CfiOnceCallBundles(
  LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  return KcfiBundles(CfiOnceType(), ctx);
}

auto spp::codegen::StampCfiClosureEnvDrop(
  llvm::Function &fn) -> void {
  // Every capture destructor has the one type, so one checks as another.
  fn.setMetadata(kCfiMd, CfiMd(fn.getContext(), {CfiClosureEnvDropType()}));
}

auto spp::codegen::CfiClosureEnvDropCallBundles(
  LlvmCtx const &ctx) -> Vec<llvm::OperandBundleDef> {
  return KcfiBundles(CfiClosureEnvDropType(), ctx);
}

auto spp::codegen::ApplyBranchTargets(
  llvm::Module &llvm_mod) -> bool {

  // Where the processor does not enforce landing pads, the type checks on
  // indirect calls already limit where one can go, more tightly than a landing
  // pad would (any function start); BTI is defence in depth over them.
  if (not DoesTargetSupportBti()) {
    if (DoesTargetSupportKcfi() and utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenCfi)) { return true; }
    llvm::errs()
      << "This target cannot enforce landing pads on indirect branches, and does not check indirect calls by type.\n"
      << "  To build without it, set 'bti = false' under [binary.codegen] in spp.toml.\n";
    return false;
  }

  // As clang marks "-mbranch-protection=bti": the attribute places the pads,
  // and the module flag gives the object its GNU property. A linked program
  // keeps the property only if every object in it has it.
  for (auto &fn : llvm_mod) {
    if (not fn.isDeclaration()) { fn.addFnAttr("branch-target-enforcement"); }
  }
  llvm_mod.addModuleFlag(llvm::Module::Min, "branch-target-enforcement", 2);
  return true;
}

auto spp::codegen::ApplyReturnSigning(
  llvm::Module &llvm_mod) -> bool {

  // Where return addresses cannot be signed, the split stack keeps what a
  // callee could overflow off the stack they are saved on; its own key fails
  // the build on a target that has none, so on is enough here.
  if (not DoesTargetSupportPacRet()) {
    if (utils::features::IsEnabled(utils::features::ConfigKey::MemoryStackSplit)) { return true; }
    llvm::errs()
      << "This target cannot sign return addresses, and does not keep what could overflow off their stack.\n"
      << "  To build without it, set 'pac_ret = false' under [binary.codegen] in spp.toml.\n";
    return false;
  }

  // As clang marks "-mbranch-protection=pac-ret": a leaf function never saves
  // its return address, so has nothing to sign ("non-leaf").
  for (auto &fn : llvm_mod) {
    if (fn.isDeclaration()) { continue; }
    fn.addFnAttr("sign-return-address", "non-leaf");
    fn.addFnAttr("sign-return-address-key", "a_key");
  }
  llvm_mod.addModuleFlag(llvm::Module::Min, "sign-return-address", 2);
  return true;
}

auto spp::codegen::ApplyCfiTypes(
  llvm::Module &llvm_mod) -> bool {
  if (not DoesTargetSupportKcfi()) {
    llvm::errs()
      << "This target cannot check indirect calls by type.\n"
      << "  To build without it, set 'cfi = false' under [binary.codegen] in spp.toml.\n";
    return false;
  }

  // The functions that exist before optimising: the coroutines
  // are not split yet, so their parts are typed by
  // "ApplyCfiCoroTypes" once they are.
  TypeCfiFunctions(llvm_mod);

  // The backend emits each function's type, and each call's
  // check, only for a module that asks for them.
  llvm_mod.addModuleFlag(llvm::Module::Override, "kcfi", 1);
  return true;
}

auto spp::codegen::ApplyCfiCoroTypes(
  llvm::Module &llvm_mod) -> void {
  // Retyping the functions typed before is harmless; the module
  // flag is not added again, as a second one fails verification.
  TypeCfiFunctions(llvm_mod);
}

auto spp::codegen::FinishCfi(
  llvm::Module &llvm_mod) -> void {

  // On Mach-O the type word before a function belongs to the atom
  // before it, which ld64 may move (a cold function, either side).
  // Prefix data gets a label of its own and turns the function into
  // an .alt_entry of it, so the word after it (the type) stays in the
  // function's atom. ELF keeps the word in the function's section.
  const auto anchor_types = TargetTriple().isOSBinFormatMachO();
  const auto anchor = llvm::ConstantInt::get(llvm::Type::getInt32Ty(llvm_mod.getContext()), 0);

  for (auto &fn : llvm_mod) {
    if (fn.isDeclaration()) { continue; }
    if (anchor_types and not fn.hasPrefixData() and fn.hasMetadata(llvm::LLVMContext::MD_kcfi_type)) {
      fn.setPrefixData(anchor);
    }

    // The calls carry their checks from where they were emitted
    // ("CfiFnCallBundles", "CfiGenCallBundles"). One that does not
    // would be the call an attacker could take anywhere, so it
    // stops the build.
    for (auto &inst : llvm::instructions(fn)) {
      const auto call = llvm::dyn_cast<llvm::CallBase>(&inst);
      if (call == nullptr or not call->isIndirectCall()) { continue; }
      if (not call->getOperandBundle(llvm::LLVMContext::OB_kcfi).has_value()) {
        spp::Ice("an indirect call in " + fn.getName().str() + " has no control-flow-integrity type");
      }
    }
  }
}
