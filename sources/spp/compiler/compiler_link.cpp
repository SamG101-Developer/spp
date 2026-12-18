module;
#include <spp/macros.hpp>
#include <spp/version.hpp>
#include <spp/codegen/llvm_passes.hpp>
#include <spp/compiler/macros.hpp>

module spp.compiler.compiler_link;
import spp.codegen.llvm_artefact;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_entry;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_harden_codegen;
import spp.codegen.llvm_harden_memory;
import spp.codegen.llvm_jump_tables;
import spp.codegen.llvm_lines;
import spp.codegen.llvm_support;
import spp.codegen.llvm_target;
import spp.compiler.ffi;
import spp.compiler.out_layout;
import spp.utils.features;
import spp.utils.files;
import spp.utils.ice;
import spp.utils.shell;
import spp.utils.stats;
import spp.utils.types;
import genex;
import llvm;
import std;

namespace spp::compiler {
  /// Record the size of "module" for the stats report, under "when": its
  /// functions with bodies, their basic blocks, and their instructions.
  static auto RecordIrSize(llvm::Module const &llvm_mod, const StrView when) -> void;

  /// Record the size of the file at "path" for the stats report, under "key".
  static auto RecordFileSize(Path const &path, Str const &key) -> void;

  /// The command the link runs, followed by the arguments after it. Either
  /// the one "[target.linkers]" names for the target (its program checked to
  /// exist, and a lone path quoted), otherwise "lld-link"
  /// for an MSVC target, "cc" for the host, and for another target its GNU
  /// cross compiler, or the newest versioned one. Nothing, reported, when
  /// none is on PATH.
  static auto LinkerCommand() -> Opt<Str>;

  /// The first of the start files the link adds (the C entry, ".init"'s
  /// frame, gcc's constructors) that has no BTI property, by name, asked of
  /// the linker driver ("-print-file-name"): the linker keeps a program's
  /// property only if every object has it, and some toolchains build these
  /// without it (Ubuntu 24.04's glibc "crti.o", Arm's gcc "crtbeginS.o").
  /// Nothing when all have it, or the driver cannot say where one is.
  static auto StartFileWithoutBti(Str const &linker, Path const &scratch) -> Opt<Str>;

  // ==== The LTO module ====

  /// One module holding every module of the compile, moved in (each context's
  /// "Module" is empty after), so the optimiser sees across them. Verified
  /// again only when "verify" (the unit tests' end product): each module was
  /// verified before it was linked.
  static auto BuildLtoModule(Vec<Unique<codegen::LlvmCtx>> const &ctxs, bool verify) -> Unique<llvm::Module>;

  // ==== Hardening ====

  /// BTI, where the link can keep it: a start file without the property
  /// would take it off the program at the link, so it is left out where it is
  /// on by default (the record says so), and refused where the project asked
  /// for it. Then the landing pads, if it is still applied.
  static auto ApplyBranchTargetsIfKept(llvm::Module &lto_module, Path const &object_file) -> bool;

  /// Every hardening measure the project has on, applied to the optimised
  /// program, one key each; false when one cannot be, having said why.
  static auto ApplyHardening(llvm::Module &lto_module, Path const &object_file) -> bool;

  /// What the program was built with, for "spp audit" to read back out of it:
  /// every on/off key, set or defaulted.
  static auto EmitRecord(llvm::Module &lto_module, OutLayout const &out) -> void;

  /// Whether the program carries a source-line table for its crash reports:
  /// whenever it has debug info to build one from.
  static auto HasLineTable(OutLayout const &out) -> bool;

  /// Build the source-line table from the object's debug info, and write it
  /// as the object linked in beside it.
  static auto EmitLineTable(llvm::Module const &lto_module, OutLayout const &out, const unsigned opt_level) -> bool;

  /// The program's objects, quoted for a link command: its own, and its
  /// source-line table's when it has one.
  static auto ObjectArgs(OutLayout const &out) -> Str;

  /// A cross build names its object first, as "spp build --target" has always
  /// printed it. Only a Linux target is linked: the link asks an ELF linker
  /// for ELF hardening. Whether to link.
  static auto ReportCrossObject(Path const &object_file) -> bool;

  // ==== The link ====

  /// Run the link "command" that builds "exe_file", saying so; a failure is
  /// reported with the command.
  static auto RunLink(Str const &command, Path const &exe_file) -> bool;

  /// Check the linked "exe_file" with "finding" (an "Unhardened..." reader):
  /// false, reported, when it cannot be read or the finding is something it
  /// was linked with, which "advice" follows.
  template <class F>
  static auto CheckLinked(Path const &exe_file, F &&finding, StrView advice) -> bool;

  /// Code in its own segments, as "[binary.link] harden" asked of the linker.
  /// Checked in the output rather than asked of the linker: binutils before
  /// 2.39 has no "--error-rwx-segments", and before 2.31 ignores "-z
  /// separate-code" with a warning.
  static auto SegmentsSeparated(Path const &exe_file) -> bool;

  /// The BTI property kept, where it was applied. The linker keeps an
  /// object's property only when every object it links has it, and drops it
  /// with no warning otherwise; checked in the output, as the loader reads it
  /// from there.
  static auto BranchTargetsKept(Path const &exe_file) -> bool;

  /// A randomised, non-executable-data image, as "[binary.link] harden" asked
  /// of a COFF or Mach-O linker: checked in the output, as the loader reads
  /// these flags from there and each linker has its own defaults.
  static auto ImageHardened(Path const &exe_file) -> bool;

  /// The lld-link options of "[binary.link] harden": a movable image, at a
  /// high-entropy address on 64 bits, with DEP. lld-link and link.exe default
  /// to each, but the record says hardening was applied, so it is asked for.
  static auto MsvcLinkHardeningFlags() -> Str;

  /// Link for an MSVC target, with lld-link's options (which link.exe shares).
  /// Each ffi library is linked through its import library ("sppc.lib") and
  /// its DLL copied beside the executable, where Windows looks for it first:
  /// there is no rpath. The C runtime is the static one, as the object names
  /// none itself ("__security_cookie" and "__C_specific_handler" come from
  /// it), so the executable needs no Visual C++ redistributable.
  static auto LinkMsvcExecutable(
    OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> bool;

  /// The ffi libraries as a cc-like link takes them, each staged into "lib/"
  /// beside the executable rather than linked where it sits, so that what the
  /// loader needs travels with what was built and the path baked into it is a
  /// relative one. A versioned library keeps its version, the name its SONAME
  /// gives and so the one the loader is asked for.
  static auto StageLibraries(OutLayout const &out, Vec<Path> const &libraries) -> Str;

  /// Binary hardening, done by attaching flags to the linker: ELF's, and
  /// MinGW's ASLR and DEP. None for Mach-O: ld64 already does each by
  /// default, and "ImageHardened" checks it did.
  static auto LinkHardeningFlags() -> Str;

  /// The command a cc-like driver links the program with: the object, the
  /// staged ffi libraries, libm and libatomic where needed, the runpath to
  /// "lib/", and the hardening flags.
  static auto CcLinkCommand(OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> Str;

  /// Link with a cc-like driver (gcc, clang, a cross gcc): ELF, Mach-O and
  /// MinGW. Each ffi library is staged into "lib/" beside the executable and
  /// found there through the runpath; on ELF the executable is then checked
  /// for the segment hardening and the BTI property it was linked to keep.
  static auto LinkCcExecutable(
    OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> bool;

  /// Link the emitted object against the ffi runtimes the project's packages
  /// ship, producing the executable. The object holds calls into the ffi
  /// runtime and nothing else external, so the link is the object plus
  /// whatever shared libraries the project's packages ship. True for a
  /// successful link.
  static auto LinkExecutable(OutLayout const &out) -> bool;
}

auto spp::compiler::RecordIrSize(llvm::Module const &llvm_mod, const StrView when) -> void {
  if (not utils::stats::Enabled()) { return; }
  auto functions = 0ull;
  auto blocks = 0ull;
  auto instructions = 0ull;
  for (auto const &fn : llvm_mod) {
    if (fn.isDeclaration()) { continue; }
    ++functions;
    blocks += fn.size();
    instructions += fn.getInstructionCount();
  }
  const auto prefix = Str("llvm.") + Str(when) + ".";
  utils::stats::Record(prefix + "functions", functions);
  utils::stats::Record(prefix + "blocks", blocks);
  utils::stats::Record(prefix + "instructions", instructions);
}

auto spp::compiler::RecordFileSize(Path const &path, Str const &key) -> void {
  if (not utils::stats::Enabled()) { return; }
  auto ec = std::error_code();
  const auto size = std::filesystem::file_size(path, ec);
  if (not ec) { utils::stats::Record(key, size); }
}

auto spp::compiler::LinkerCommand() -> Opt<Str> {
  // Get the linker for the target, either specified in the toml file, or
  // "cc" for the host target.
  const auto folder = Str(codegen::TargetFolderName());
  if (const auto named = utils::features::Linker(folder); named.has_value()) {
    if (auto command = utils::shell::FindCommand(*named); command.has_value()) { return command; }
    std::cerr
      << "Error: no linker for " << folder << ": '" << *named << "', which [target.linkers] names, does not start "
      << "with a program that is there (neither an executable file nor a program on PATH).\n"
      << "  Name the program by its full path, or as it is found on PATH. A path with spaces can be given on its "
      << "own, or quoted inside the string when arguments follow it.\n";
    return Nullopt;
  }

  // The object is built against the MSVC runtime ("__security_cookie",
  // "__C_specific_handler"); "cc" on Windows is whatever GNU toolchain is
  // on PATH, whose runtime has neither. lld-link finds the MSVC and Windows
  // SDK libraries itself.
  if (codegen::TargetTriple().isWindowsMSVCEnvironment()) {
    if (utils::shell::FindProgram("lld-link").has_value()) { return Str("lld-link"); }
    std::cerr
      << "Error: no linker for " << folder << ": 'lld-link' is not on PATH.\n"
      << "  Install LLVM (lld-link ships with it), or name one under [target.linkers] in spp.toml, as "
      << folder << " = \"link\" from a Visual Studio developer prompt.\n";
    return Nullopt;
  }
  if (codegen::TargetIsHost()) { return Str("cc"); }

  // Create a target specific "gcc" program name, and if it is found on the
  // system, return it.
  auto gcc = Str(codegen::TargetGnuTriple()) + "-gcc";
  if (utils::shell::FindProgram(gcc).has_value()) { return gcc; }

  // Otherwise, find the newest version of the gcc on the system (like
  // "xyz-gcc-14"), and use that.
  if (const auto versioned = utils::shell::FindNewestVersion(gcc); versioned.has_value()) {
    return utils::files::NativeString(versioned->filename());
  }

  // If nothing was found, then output an error, and return Nullopt.
  std::cerr
    << "Error: no linker for " << folder << ": neither '" << gcc
    << "' nor '" << gcc << "-N' is on PATH.\n"
    << "  Install the target's cross compiler (on Debian or Ubuntu, 'gcc-"
    << codegen::TargetGnuTriple()
    << "'), or name one under [target.linkers] in spp.toml, as "
    << folder << " = \"...\".\n";
  return Nullopt;
}

auto spp::compiler::StartFileWithoutBti(Str const &linker, Path const &scratch) -> Opt<Str> {
  const auto pie = codegen::TargetIsPositionIndependent();
  for (const auto name : {pie ? "Scrt1.o" : "crt1.o", "crti.o", pie ? "crtbeginS.o" : "crtbegin.o",
         pie ? "crtendS.o" : "crtend.o", "crtn.o"}) {
    const auto query = linker + " -print-file-name=" + name + " > "
      + utils::shell::Quote(utils::files::NativeString(scratch));
    if (utils::shell::Run(query) != 0) { continue; }
    auto found = utils::files::ReadFile(scratch);
    while (not found.empty() and (found.back() == '\n' or found.back() == '\r')) { found.pop_back(); }
    if (found.empty() or found == name) { continue; }
    const auto gap = codegen::UnguardedBranchTargets(found.c_str());
    if (gap and gap->has_value()) { return Str(name); }
  }
  return Nullopt;
}

auto spp::compiler::BuildLtoModule(
  Vec<Unique<codegen::LlvmCtx>> const &ctxs, const bool verify) -> Unique<llvm::Module> {
  auto lto_module = MakeUnique<llvm::Module>("spp.lto", *ctxs[0]->Context);
  codegen::ApplyTargetToModule(*lto_module);

  // Link every module into the special lto "root" module. This creates one
  // meta-module containing all the definitions.
  auto names = Vec<Str>();
  auto modules = Vec<void*>();
  for (auto const &ctx : ctxs | genex::views::ptr) {
    names.emplace_back(ctx->Module->getName().str());
    modules.emplace_back(ctx->Module.release());
  }
  if (const auto failed = codegen::LinkIntoLtoModule(lto_module.get(), modules.data(), modules.size()); failed >= 0) {
    Ice("could not link module " + names[static_cast<std::size_t>(failed)] + " into the lto module");
  }

  // The combined module checked, for the unit tests, which stop here.
  if (not verify) { return lto_module; }
  if (const auto errors = VerifyErrors(*lto_module); errors.has_value()) { Ice("invalid lto module:\n" + *errors); }
  return lto_module;
}

auto spp::compiler::WriteIr(llvm::Module const &module, Path const &path) -> void {
  auto ec = std::error_code();
  auto out = llvm::raw_fd_ostream(utils::files::NativeString(path), ec, llvm::sys::fs::OF_None);
  if (ec) {
    llvm::errs() << "Could not write " << utils::files::NativeString(path) << ": " << ec.message() << "\n";
    return;
  }
  module.print(out, nullptr);
}

auto spp::compiler::VerifyErrors(llvm::Module const &module) -> Opt<Str> {
  auto details = Str();
  auto stream = llvm::raw_string_ostream(details);
  if (not llvm::verifyModule(module, &stream)) { return Nullopt; }
  return details;
}

auto spp::compiler::ApplyBranchTargetsIfKept(llvm::Module &lto_module, Path const &object_file) -> bool {
  if (codegen::DoesTargetSupportBti()) {
    const auto linker = LinkerCommand();
    if (not linker) { return false; }
    if (const auto file = StartFileWithoutBti(*linker, object_file.parent_path() / "start-file.txt")) {
      if (utils::features::IsExplicit(utils::features::ConfigKey::BinaryCodegenBti)) {
        std::cerr
          << "Error: 'bti = true' in [binary.codegen] cannot be applied: the toolchain's " << *file
          << " has no BTI property, so no program linked with it keeps one.\n"
          << "  Use a toolchain built with branch protection, or set 'bti = false'.\n";
        return false;
      }
      utils::features::LeaveOut(
        utils::features::ConfigKey::BinaryCodegenBti, "the toolchain's " + *file + " has no BTI property");
    }
  }
  return not utils::features::IsApplied(utils::features::ConfigKey::BinaryCodegenBti, codegen::TargetIsLinux())
    or codegen::ApplyBranchTargets(lto_module);
}

auto spp::compiler::ApplyHardening(llvm::Module &lto_module, Path const &object_file) -> bool {
  FEATURE_GATE(MemoryStackProtect) { codegen::ApplyStackProtector(lto_module); }
  FEATURE_GATE(MemoryStackProbe) { codegen::ApplyStackClashProtection(lto_module); }
  FEATURE_GATE(MemoryStackSplit) { codegen::ApplySafeStack(lto_module); }
  FEATURE_GATE(BinaryCodegenSls) { if (not codegen::ApplySlsHardening(lto_module)) { return false; } }
  FEATURE_GATE(BinaryCodegenScrub) { if (not codegen::ApplyRegisterScrubbing(lto_module)) { return false; } }
  FEATURE_GATE(BinaryCodegenCfi) { codegen::FinishCfi(lto_module); }
  FEATURE_GATE(BinaryCodegenJumpTableBounds) { codegen::ApplyHardenedJumpTables(lto_module); }
  FEATURE_GATE(BinaryCodegenFfiUnwindGuard) { if (not codegen::ApplyFfiUnwindGuard(lto_module)) { return false; } }
  FEATURE_GATE(BinaryCodegenBti) { if (not ApplyBranchTargetsIfKept(lto_module, object_file)) { return false; } }
  FEATURE_GATE(BinaryCodegenPacRet) { if (not codegen::ApplyReturnSigning(lto_module)) { return false; } }
  codegen::ApplyUnwindTables(lto_module);
  return true;
}

auto spp::compiler::EmitRecord(llvm::Module &lto_module, OutLayout const &out) -> void {
  const auto record = std::format(
    "spp {}\ntarget {}\nmode {}\n{}", SPP_VERSION, codegen::TargetFolderName(),
    ModeName(out.Mode),
    utils::features::EffectiveSettings(codegen::TargetIsLinux()));
  codegen::EmitHardeningRecord(lto_module, record.c_str());
}

auto spp::compiler::HasLineTable(OutLayout const &out) -> bool {
  return utils::features::DebugInfoLevel(out.Mode == BuildMode::DEV) != utils::features::DebugInfo::None;
}

auto spp::compiler::EmitLineTable(llvm::Module const &lto_module, OutLayout const &out, const unsigned opt_level) -> bool {
  const auto object_file = out.ObjectFile();
  const auto table = codegen::BuildLineTable(
    object_file, out.Root, lto_module.getDataLayout().getGlobalPrefix());
  if (not table.has_value()) {
    llvm::errs() << "Could not read " << utils::files::DisplayString(object_file) << " for its source lines\n";
    return false;
  }
  return codegen::EmitLineTableObject(lto_module, *table, out.LineTableFile(), opt_level);
}

auto spp::compiler::ObjectArgs(OutLayout const &out) -> Str {
  auto args = " " + utils::shell::Quote(utils::files::NativeString(out.ObjectFile()));
  if (HasLineTable(out)) {
    args += " " + utils::shell::Quote(utils::files::NativeString(out.LineTableFile()));
  }
  return args;
}

auto spp::compiler::ReportCrossObject(Path const &object_file) -> bool {
  if (codegen::TargetIsHost()) { return true; }
  std::cout
    << "Built object for " << codegen::TargetFolderName() << ": "
    << utils::files::DisplayString(object_file) << '\n';
  if (codegen::TargetIsLinux()) { return true; }
  std::cout
    << "Not linking: only a Linux target is linked here, and "
    << codegen::TargetFolderName() << " is not one." << '\n';
  return false;
}

auto spp::compiler::RunLink(Str const &command, Path const &exe_file) -> bool {
  std::cout << "Linking: " << exe_file.string() << '\n';
  if (const auto status = utils::shell::Run(command); status != 0) {
    llvm::errs() << "Linking failed (" << status << "): " << command << "\n";
    return false;
  }
  return true;
}

template <class F>
auto spp::compiler::CheckLinked(Path const &exe_file, F &&finding, StrView advice) -> bool {
  const auto found = finding(utils::files::NativeString(exe_file).c_str());
  if (not found) {
    std::cerr
      << "Error: cannot read the linked " << exe_file.string()
      << ": " << found.error() << "\n";
    return false;
  }
  if (found->has_value()) {
    std::cerr
      << "Error: " << exe_file.string() << " was linked with "
      << **found << ".\n" << advice;
    return false;
  }
  return true;
}

auto spp::compiler::SegmentsSeparated(Path const &exe_file) -> bool {
  return CheckLinked(
    exe_file, codegen::UnhardenedSegments,
    "  The linker does not separate code from data:"
    "use binutils 2.31 or newer (on RHEL 8, gcc-toolset-12), or set"
    "'harden = false' under [binary.link] in spp.toml.\n");
}

auto spp::compiler::BranchTargetsKept(Path const &exe_file) -> bool {
  if (not codegen::DoesTargetSupportBti()
    or not utils::features::IsApplied(utils::features::ConfigKey::BinaryCodegenBti, codegen::TargetIsLinux())) {
    return true;
  }
  return CheckLinked(
    exe_file, codegen::UnguardedBranchTargets,
    "  An object or archive linked in was built without landing pads (gcc or clang:\n"
    "  -mbranch-protection=bti), or set 'bti = false' under [binary.codegen] in spp.toml.\n");
}

auto spp::compiler::ImageHardened(Path const &exe_file) -> bool {
  return CheckLinked(
    exe_file, codegen::UnhardenedImage,
    "  The linker did not apply ASLR and DEP to the executable: use a linker that does, or set\n"
    "  'harden = false' under [binary.link] in spp.toml.\n");
}

auto spp::compiler::MsvcLinkHardeningFlags() -> Str {
  auto flags = Str(" /dynamicbase /nxcompat");
  if (codegen::TargetTriple().isArch64Bit()) { flags += " /highentropyva"; }
  return flags;
}

auto spp::compiler::LinkMsvcExecutable(
  OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> bool {
  const auto exe_file = out.ExecutablePath();
  auto command = linker
    + " /nologo /subsystem:console"
    + " /out:" + utils::shell::Quote(utils::files::NativeString(exe_file))
    + ObjectArgs(out);

  for (auto const &lib : libraries) {
    const auto import = ffi::ImportLibraryOf(lib);
    SPP_ASSERT(import.has_value());
    std::filesystem::copy_file(
      lib, exe_file.parent_path() / lib.filename(), std::filesystem::copy_options::overwrite_existing);
    command += " " + utils::shell::Quote(utils::files::NativeString(*import));
  }
  command += " libcmt.lib libvcruntime.lib libucrt.lib kernel32.lib";
  FEATURE_GATE(BinaryLinkHarden) { command += MsvcLinkHardeningFlags(); }
  if (not RunLink(command, exe_file)) { return false; }
  FEATURE_GATE(BinaryLinkHarden) { if (not ImageHardened(exe_file)) { return false; } }
  return true;
}

auto spp::compiler::StageLibraries(OutLayout const &out, Vec<Path> const &libraries) -> Str {
  const auto lib_dir = out.LibRoot();
  std::filesystem::create_directories(lib_dir);

  // Every ffi library is a direct dependency on ELF, used or not. One may need
  // another ("libssl.so.4" needs "libcrypto.so.4"), and the executable's
  // "$ORIGIN/lib" runpath does not apply to a library's own dependencies: if
  // "--as-needed" (the default of many distributions' cc) dropped the one the
  // program never calls, the loader would look for it everywhere but beside the
  // executable, and pick up another build of it or none.
  const auto elf = codegen::TargetTriple().isOSBinFormatELF();
  auto args = Str();
  if (elf and not libraries.empty()) { args += " -Wl,--push-state,--no-as-needed"; }
  for (auto const &lib : libraries) {
    const auto staged = lib_dir / lib.filename();
    std::filesystem::copy_file(lib, staged, std::filesystem::copy_options::overwrite_existing);
    args += " " + utils::shell::Quote(utils::files::NativeString(staged));
  }
  if (elf and not libraries.empty()) { args += " -Wl,--pop-state"; }
  return args;
}

auto spp::compiler::LinkHardeningFlags() -> Str {
  const auto &triple = codegen::TargetTriple();
  if (triple.isOSBinFormatCOFF()) {
    auto flags = Str();
    FEATURE_GATE(BinaryLinkHarden) {
      flags += " -Wl,--dynamicbase,--nxcompat"; // Movable image, and data that cannot run.
      if (triple.isArch64Bit()) { flags += " -Wl,--high-entropy-va"; } // Moved over the whole 64-bit space.
    }
    return flags;
  }
  if (not triple.isOSBinFormatELF()) { return Str(); }
  auto flags = Str();

  // Asked for whether or not hardening is on: a gcc configured to default to
  // PIE would otherwise link a fixed-address object as one.
  if (not codegen::TargetIsPositionIndependent()) { flags += " -no-pie"; }
  FEATURE_GATE(BinaryLinkHarden) {
    if (codegen::TargetIsPositionIndependent()) {
      flags += " -pie"; // No fixed load address to write an exploit against.
    }
    flags += " -Wl,-z,relro,-z,now"; // Read-only after startup, and nothing left to bind later.
    flags += " -Wl,-z,noexecstack"; // The stack is data; say so in the header rather than by accident.
    flags += " -Wl,-z,separate-code"; // Code in its own mapping, so no data shares a page with it.
    flags += " -Wl,-z,defs"; // A symbol nothing defines is a link error, not a run-time surprise.
    flags += " -Wl,-z,text"; // A text relocation is a link error, so code is never writable at load.
  }
  return flags;
}

auto spp::compiler::CcLinkCommand(OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> Str {
  const auto &triple = codegen::TargetTriple();
  const auto obj_filepath = utils::files::NativeString(out.ObjectFile());
  auto command = linker
    + " -o " + utils::shell::Quote(utils::files::NativeString(out.ExecutablePath()))
    + ObjectArgs(out)
    + StageLibraries(out, libraries);

  // Add the "libm" math library flag for everything except COFF objects, which
  // carry their own math functions.
  if (not triple.isOSBinFormatCOFF()) { command += " -lm"; }

  // Add the "libatomic" library for linux when the compiled program actually
  // needs it (when LLVM cannot lower atomics to intrinsics - on some
  // cross-codegen esoteric systems).
  if (triple.isOSLinux() and codegen::ImportsAtomicLibcalls(obj_filepath.c_str())) {
    command += " -latomic";
  }

  // Tell the executable to look for the shared libraries in a lib folder next
  // to the executable.
  if (triple.isOSBinFormatELF()) { command += " -Wl,-rpath,'$ORIGIN/lib'"; }
  if (triple.isOSBinFormatMachO()) { command += " -Wl,-rpath,@loader_path/lib"; }
  return command + LinkHardeningFlags();
}

auto spp::compiler::LinkCcExecutable(
  OutLayout const &out, Str const &linker, Vec<Path> const &libraries) -> bool {
  const auto exe_file = out.ExecutablePath();
  if (not RunLink(CcLinkCommand(out, linker, libraries), exe_file)) { return false; }
  FEATURE_GATE(BinaryLinkHarden) {
    if (not SegmentsSeparated(exe_file) or not ImageHardened(exe_file)) { return false; }
  }
  FEATURE_GATE(BinaryCodegenBti) { if (not BranchTargetsKept(exe_file)) { return false; } }
  return true;
}

auto spp::compiler::LinkExecutable(OutLayout const &out) -> bool {
  // Determine the linker command, and ensure that it exists (that a linker was
  // found).
  const auto linker = LinkerCommand();
  if (not linker.has_value()) { return false; }

  // Get the ffi libraries specifically for the target. The stub is always
  // present (and pre-checked), so the analysis can pass, but the execution
  // requires a target specific FFI shared library present, per FFI library.
  const auto libraries = ffi::Libraries(out.Root);
  if (not libraries.has_value()) { return false; }

  // Fortification, RELRO and segments of the FFI libraries; a check the
  // target cannot have was left out before the record was written.
  FEATURE_GATE(BinaryLinkFortifiedFfi) { if (not ffi::CheckFortified(out.Root, *libraries)) { return false; } }
  FEATURE_GATE(BinaryLinkRelroFfi) { if (not ffi::CheckRelro(out.Root, *libraries)) { return false; } }
  FEATURE_GATE(BinaryLinkSegmentsFfi) { if (not ffi::CheckSegments(out.Root, *libraries)) { return false; } }

  // Link the way the target's linker takes it, then report the executable.
  const auto linked = codegen::TargetTriple().isWindowsMSVCEnvironment()
    ? LinkMsvcExecutable(out, *linker, *libraries)
    : LinkCcExecutable(out, *linker, *libraries);
  if (not linked) { return false; }
  std::cout
    << "Built executable: " << out.ExecutablePath().string() << '\n';
  return true;
}

auto spp::compiler::LinkTimeOptimize(
  Vec<Unique<codegen::LlvmCtx>> const &ctxs, const StrView entry,
  OutLayout const &out, const unsigned opt_level, const bool verify_only, const bool emit_ir) -> bool {
  // Failsafe guard; this should never trigger, as there must always be one s++
  // module present for the compiler to build/run.
  if (ctxs.empty()) { return true; }
  utils::stats::BeginPhase("lto-link");
  const auto lto_module = BuildLtoModule(ctxs, verify_only);

  // The unit tests stop here: the combined module is valid, and optimising,
  // emitting and linking it would add nothing more.
  if (verify_only) { return true; }

  // A call through a closure-typed value can name its closure's function now
  // that every module is in one: the generic instance calling it was often
  // emitted in another module than the closure.
  codegen::DirectClosureCalls(*lto_module);

  // Internalize all the definitions in the lto module before optimizing. The C
  // entry point is added before internalizing, so that it is the thing being
  // kept and the S++ one it calls is free to be internalized into it along with
  // everything else.
  const auto has_entry_point = not entry.empty();
  if (has_entry_point) {
    codegen::EmitCEntryPoint(
      *lto_module, Str(entry).c_str(),
      utils::features::IsEnabled(utils::features::ConfigKey::MemoryStackSplit),
      utils::features::IsApplied(utils::features::ConfigKey::MemoryMapDenyWx, codegen::TargetIsLinux()),
      utils::features::IsApplied(utils::features::ConfigKey::MemoryMapSeal, codegen::TargetIsLinux()));
    if (HasLineTable(out)) { codegen::RegisterLineTable(*lto_module); }
    constexpr auto preserved = "main";
    codegen::RunInternalizePass(lto_module.get(), &preserved, 1);
  }

  // Control-flow integrity types its functions before optimising, as llvm's
  // passes keep "kcfi_type" on a function they rebuild but not s++'s own
  // records; its calls are checked with the rest of the hardening below.
  FEATURE_GATE(BinaryCodegenCfi, has_entry_point) {
    if (not codegen::ApplyCfiTypes(*lto_module)) { return false; }
  }

  // Every function is built for the chosen CPU ("[target.floor] cpu"),
  // named on it, as a function's own target features would be; and
  // sppc's allocation functions are named as such, so LLVM treats them
  // as "malloc" and "free".
  codegen::ApplyTargetToFunctions(*lto_module);
  codegen::ApplyRuntimeAllocatorAttrs(*lto_module);

  // Run the standard optimization pipeline across the LTO module, using the
  // optimization level from "rel" (O3) vs "dev" (O0).
  RecordIrSize(*lto_module, "before_opt");
  utils::stats::BeginPhase("optimise");
  const auto cfi = has_entry_point
    and utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenCfi);
  codegen::RunOptimizationPipeline(
    lto_module.get(), codegen::SelectedTargetMachine(), opt_level,
    cfi ? +[](void *llvm_mod) { codegen::ApplyCfiCoroTypes(*static_cast<llvm::Module*>(llvm_mod)); } : nullptr,
    utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenAirIntegers),
    utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenFloatChecks));
  RecordIrSize(*lto_module, "after_opt");
  utils::stats::BeginPhase("write-ir-and-harden");
  if (emit_ir) { WriteIr(*lto_module, out.LtoIrFile()); }

  // Only a program gets built into something runnable. A library has no entry
  // point, so there is nothing for a linker to make an executable out of, and
  // the ir is the whole of what it produces.
  if (not has_entry_point) { return true; }

  // Harden the program, record what it was built with, and emit its object.
  const auto object_file = out.ObjectFile();
  if (not ApplyHardening(*lto_module, object_file)) { return false; }
  EmitRecord(*lto_module, out);
  utils::stats::BeginPhase("emit-object");
  if (not codegen::EmitObjectFile(
    *lto_module, utils::files::NativeString(object_file).c_str(), opt_level)) { return false; }
  RecordFileSize(object_file, "object.bytes");
  if (HasLineTable(out) and not EmitLineTable(*lto_module, out, opt_level)) {
    return false;
  }

  // Link the executable up, where the target is linked here at all.
  if (not ReportCrossObject(object_file)) { return true; }
  utils::stats::BeginPhase("link");
  const auto linked = LinkExecutable(out);
  if (linked) { RecordFileSize(out.ExecutablePath(), "executable.bytes"); }
  return linked;
}
