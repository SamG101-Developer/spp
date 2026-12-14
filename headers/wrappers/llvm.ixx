module;
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringSet.h>
#include <llvm/Analysis/RuntimeLibcallInfo.h>
#include <llvm/Analysis/TargetLibraryInfo.h>
#include <llvm/Analysis/TargetTransformInfo.h>
#include <llvm/Analysis/ValueTracking.h>
#include <llvm/DebugInfo/DIContext.h>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/DIBuilder.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/DiagnosticInfo.h>
#include <llvm/IR/DiagnosticPrinter.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InlineAsm.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/RuntimeLibcalls.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Verifier.h>
#include <llvm/MC/MCSubtargetInfo.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Object/COFF.h>
#include <llvm/Object/ELFObjectFile.h>
#include <llvm/Object/MachO.h>
#include <llvm/Object/ObjectFile.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/SHA256.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/DebugInfo/DWARF/DWARFContext.h>
#include <llvm/Transforms/Utils/Local.h>
#include <llvm/Transforms/Utils/ModuleUtils.h>

/// The llvm module is used for all backend codegen, target/host platform
/// management, manual IR lowering, etc.
export module llvm;

export namespace llvm {
  using ::llvm::operator==;
  using ::llvm::operator!=;
  using ::llvm::operator<;
  using ::llvm::operator+;
  using ::llvm::operator-;

  using ::llvm::cast;
  using ::llvm::dyn_cast;
  using ::llvm::dyn_cast_or_null;
  using ::llvm::errs;
  using ::llvm::outs;
  using ::llvm::isa;
  using ::llvm::install_fatal_error_handler;
  using ::llvm::verifyFunction;
  using ::llvm::verifyModule;
  using ::llvm::appendToUsed;
  using ::llvm::changeToInvokeAndSplitBasicBlock;
  using ::llvm::consumeError;
  using ::llvm::endianness;
  using ::llvm::Error;
  using ::llvm::createTargetTransformInfoWrapperPass;
  using ::llvm::instructions;
  using ::llvm::toString;
  using ::llvm::to_integer;
  using ::llvm::InitializeAllAsmPrinters;
  using ::llvm::InitializeAllTargetInfos;
  using ::llvm::InitializeAllTargetMCs;
  using ::llvm::InitializeAllTargets;
  using ::llvm::InitializeNativeTarget;
  using ::llvm::InitializeNativeTargetAsmPrinter;
  using ::llvm::raw_fd_ostream;
  using ::llvm::raw_string_ostream;
  using ::llvm::fltSemantics;

  using ::llvm::Align;
  using ::llvm::AllocaInst;
  using ::llvm::APInt;
  using ::llvm::APFloat;
  using ::llvm::APFloatBase;
  using ::llvm::Argument;
  using ::llvm::maximum;
  using ::llvm::minimum;
  using ::llvm::ArrayRef;
  using ::llvm::ArrayType;
  using ::llvm::AtomicOrdering;
  using ::llvm::AtomicRMWInst;
  using ::llvm::AllocFnKind;
  using ::llvm::Attribute;
  using ::llvm::BasicBlock;
  using ::llvm::BlockAddress;
  using ::llvm::CallBase;
  using ::llvm::CallInst;
  using ::llvm::CodeGenFileType;
  using ::llvm::CodeGenOptLevel;
  using ::llvm::computeConstantRange;
  using ::llvm::Constant;
  using ::llvm::ConstantAsMetadata;
  using ::llvm::ConstantArray;
  using ::llvm::ConstantDataArray;
  using ::llvm::ConstantFolder;
  using ::llvm::ConstantInt;
  using ::llvm::ConstantFP;
  using ::llvm::ConstantPointerNull;
  using ::llvm::ConstantRange;
  using ::llvm::ConstantTokenNone;
  using ::llvm::ConstantStruct;
  using ::llvm::DEBUG_METADATA_VERSION;
  using ::llvm::DataLayout;
  using ::llvm::DebugLoc;
  using ::llvm::DIBuilder;
  using ::llvm::DIInliningInfo;
  using ::llvm::DILineInfo;
  using ::llvm::DILineInfoSpecifier;
  using ::llvm::DICompileUnit;
  using ::llvm::DICompositeType;
  using ::llvm::DIExpression;
  using ::llvm::DIFile;
  using ::llvm::DILexicalBlock;
  using ::llvm::DILocalScope;
  using ::llvm::DILocalVariable;
  using ::llvm::DILocation;
  using ::llvm::DINode;
  using ::llvm::DIScope;
  using ::llvm::DISubprogram;
  using ::llvm::DISubroutineType;
  using ::llvm::DIType;
  using ::llvm::DiagnosticHandler;
  using ::llvm::DiagnosticInfo;
  using ::llvm::DiagnosticPrinterRawOStream;
  using ::llvm::DWARFContext;
  using ::llvm::LoadedObjectInfo;
  using ::llvm::FixedVectorType;
  using ::llvm::Function;
  using ::llvm::FunctionCallee;
  using ::llvm::FunctionType;
  using ::llvm::GlobalValue;
  using ::llvm::GlobalVariable;
  using ::llvm::GetElementPtrInst;
  using ::llvm::IndirectBrInst;
  using ::llvm::InlineAsm;
  using ::llvm::IRBuilder;
  using ::llvm::IRBuilderBase;
  using ::llvm::IRBuilderCallbackInserter;
  using ::llvm::Instruction;
  using ::llvm::IntegerType;
  using ::llvm::LLVMContext;
  using ::llvm::MCSubtargetInfo;
  using ::llvm::MaybeAlign;
  using ::llvm::MDNode;
  using ::llvm::MDString;
  using ::llvm::Metadata;
  using ::llvm::MetadataAsValue;
  using ::llvm::Module;
  using ::llvm::OperandBundleDef;
  using ::llvm::PointerType;
  using ::llvm::PHINode;
  using ::llvm::RuntimeLibraryInfoWrapper;
  using ::llvm::SHA256;
  using ::llvm::SmallVector;
  using ::llvm::StringLiteral;
  using ::llvm::StringRef;
  using ::llvm::StringSet;
  using ::llvm::SimplifyQuery;
  using ::llvm::StructType;
  using ::llvm::SwitchInst;
  using ::llvm::Target;
  using ::llvm::TargetLibraryInfoImpl;
  using ::llvm::TargetLibraryInfoWrapperPass;
  using ::llvm::TargetMachine;
  using ::llvm::TargetOptions;
  using ::llvm::TargetRegistry;
  using ::llvm::Triple;
  using ::llvm::Twine;
  using ::llvm::Type;
  using ::llvm::UnreachableInst;
  using ::llvm::TypeSize;
  using ::llvm::PoisonValue;
  using ::llvm::UndefValue;
  using ::llvm::UWTableKind;
  using ::llvm::Value;

  using ::llvm::DS_Warning;
  using ::llvm::DS_Error;

  namespace RTLIB {
    using ::llvm::RTLIB::RuntimeLibcallsInfo;
    using ::llvm::RTLIB::Unsupported;
  }

  namespace sys {
    using ::llvm::sys::getDefaultTargetTriple;
    using ::llvm::sys::getHostCPUFeatures;
    using ::llvm::sys::getHostCPUName;
  }

  namespace sys::fs {
    using ::llvm::sys::fs::getMainExecutable;
    using ::llvm::sys::fs::OpenFlags;
    using ::llvm::sys::fs::OF_None;
  }

  namespace legacy {
    using ::llvm::legacy::PassManager;
  }

  namespace mdconst {
    using ::llvm::mdconst::extract;
  }

  namespace object {
    using ::llvm::object::COFFObjectFile;
    using ::llvm::object::ELF32BE;
    using ::llvm::object::ELF32LE;
    using ::llvm::object::ELF64BE;
    using ::llvm::object::ELF64LE;
    using ::llvm::object::ELFFile;
    using ::llvm::object::ELFObjectFileBase;
    using ::llvm::object::MachOObjectFile;
    using ::llvm::object::ObjectFile;
    using ::llvm::object::SectionRef;
    using ::llvm::object::SymbolRef;
    using ::llvm::object::make_error_code;
  }

  namespace COFF {
    using ::llvm::COFF::IMAGE_DLL_CHARACTERISTICS_DYNAMIC_BASE;
    using ::llvm::COFF::IMAGE_DLL_CHARACTERISTICS_HIGH_ENTROPY_VA;
    using ::llvm::COFF::IMAGE_DLL_CHARACTERISTICS_NX_COMPAT;
    using ::llvm::COFF::IMAGE_FILE_RELOCS_STRIPPED;
  }

  namespace MachO {
    using ::llvm::MachO::MH_ALLOW_STACK_EXECUTION;
    using ::llvm::MachO::MH_PIE;
  }

  namespace ELF {
    using ::llvm::ELF::DF_1_NOW;
    using ::llvm::ELF::DF_BIND_NOW;
    using ::llvm::ELF::DT_BIND_NOW;
    using ::llvm::ELF::DT_FLAGS;
    using ::llvm::ELF::DT_FLAGS_1;
    using ::llvm::ELF::GNU_PROPERTY_AARCH64_FEATURE_1_AND;
    using ::llvm::ELF::GNU_PROPERTY_AARCH64_FEATURE_1_BTI;
    using ::llvm::ELF::NT_GNU_PROPERTY_TYPE_0;
    using ::llvm::ELF::PF_W;
    using ::llvm::ELF::PF_X;
    using ::llvm::ELF::PT_GNU_RELRO;
    using ::llvm::ELF::PT_LOAD;
    using ::llvm::ELF::SHN_UNDEF;
    using ::llvm::ELF::SHT_DYNSYM;
    using ::llvm::ELF::SHT_NOTE;
  }

  namespace dwarf {
    using ::llvm::dwarf::DW_ATE_boolean;
    using ::llvm::dwarf::DW_ATE_float;
    using ::llvm::dwarf::DW_ATE_signed;
    using ::llvm::dwarf::DW_ATE_unsigned;
    using ::llvm::dwarf::DW_LANG_Rust;
    using ::llvm::dwarf::DW_OP_deref;
    using ::llvm::dwarf::DW_TAG_inlined_subroutine;
    using ::llvm::dwarf::DW_TAG_subprogram;
  }

  namespace PICLevel {
    using ::llvm::PICLevel::BigPIC;
  }

  namespace PIELevel {
    using ::llvm::PIELevel::Large;
  }

  namespace Reloc {
    using ::llvm::Reloc::PIC_;
    using ::llvm::Reloc::Static;
  }

  namespace CodeModel {
    using ::llvm::CodeModel::Large;
  }

  namespace Intrinsic {
    using ::llvm::Intrinsic::getName;
    using ::llvm::Intrinsic::getOrInsertDeclaration;
    using ::llvm::Intrinsic::IndependentIntrinsics;

    using ::llvm::Intrinsic::abs;
    using ::llvm::Intrinsic::acos;
    using ::llvm::Intrinsic::asin;
    using ::llvm::Intrinsic::atan;
    using ::llvm::Intrinsic::atan2;
    using ::llvm::Intrinsic::ceil;
    using ::llvm::Intrinsic::convert_from_arbitrary_fp;
    using ::llvm::Intrinsic::convert_to_arbitrary_fp;
    using ::llvm::Intrinsic::cos;
    using ::llvm::Intrinsic::exp;
    using ::llvm::Intrinsic::exp2;
    using ::llvm::Intrinsic::fabs;
    using ::llvm::Intrinsic::floor;
    using ::llvm::Intrinsic::log;
    using ::llvm::Intrinsic::log10;
    using ::llvm::Intrinsic::log2;
    using ::llvm::Intrinsic::pow;
    using ::llvm::Intrinsic::sin;
    using ::llvm::Intrinsic::sqrt;
    using ::llvm::Intrinsic::tan;
    using ::llvm::Intrinsic::ctlz;

    using ::llvm::Intrinsic::memset;
    using ::llvm::Intrinsic::trap;
    using ::llvm::Intrinsic::debugtrap;

    using ::llvm::Intrinsic::sadd_with_overflow;
    using ::llvm::Intrinsic::uadd_with_overflow;
    using ::llvm::Intrinsic::smul_with_overflow;
    using ::llvm::Intrinsic::umul_with_overflow;
    using ::llvm::Intrinsic::ssub_with_overflow;
    using ::llvm::Intrinsic::usub_with_overflow;

    using ::llvm::Intrinsic::coro_alloc;
    using ::llvm::Intrinsic::coro_begin;
    using ::llvm::Intrinsic::coro_destroy;
    using ::llvm::Intrinsic::coro_done;
    using ::llvm::Intrinsic::coro_end;
    using ::llvm::Intrinsic::coro_free;
    using ::llvm::Intrinsic::coro_id;
    using ::llvm::Intrinsic::coro_promise;
    using ::llvm::Intrinsic::coro_resume;
    using ::llvm::Intrinsic::coro_size;
    using ::llvm::Intrinsic::coro_suspend;
  }
}
