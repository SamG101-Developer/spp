module;
#include <spp/macros.hpp>

export module spp.analyse.utils.annotation_utils;
import spp.utils.types;
import std;

use(spp::analyse::utils::annotation_utils, struct AnnotationInfo);
use(spp::analyse::utils::annotation_utils, enum class BuiltinAnnotation);
use(spp::asts, struct AnnotationAst);

/// The AnnotationInfo holds a small set of metadata about an annotation, used
/// to enforce the validity of an annotation application like "!virtual_method".
SPP_EXP_CLS struct spp::analyse::utils::annotation_utils::AnnotationInfo {
  /// The kinds of ast an annotation can be on, each the value of its constant in
  /// "std::annotations::Annotation".
  constexpr static auto kFunctionCtx = 1;
  constexpr static auto kMethodCtx = 2;
  constexpr static auto kExtMethodCtx = 4;
  constexpr static auto kClassCtx = 8;
  constexpr static auto kTypeStmtCtx = 16;
  constexpr static auto kCmpStmtCtx = 32;
  constexpr static auto kSupCtx = 64;
  constexpr static auto kAttributeCtx = 128;
  constexpr static auto kExtTypeStmtCtx = 256;
  constexpr static auto kExtCmpStmtCtx = 512;

  /// For functions that themselves are annotations, like "fun public" is, bind
  /// the "!annotation" annotation onto it. This is the function's
  /// annotation-info's "definition".
  AnnotationAst *Definition = nullptr;

  /// The contexts the annotation may be applied to (its "target" mask, a
  /// constant of the definition), worked out the first time an application of
  /// it is checked.
  Opt<std::uint64_t> AllowedMask;

  AnnotationInfo() = default;
  AnnotationInfo(AnnotationInfo const &) = default;
  ~AnnotationInfo() = default;
};

/// The builtin annotations as enum keys. Each binds behaviour to what it
/// annotates (a function, a class, etc), so the compiler acts on it. Anything
/// else is "kNone" (a custom annotation in the future). "kCfg" is acted on
/// before analysis, by its written name ("compiler/cfg.cpp"), and "kVersioned"
/// is documentation only.
SPP_EXP_CLS enum class spp::analyse::utils::annotation_utils::BuiltinAnnotation {
  kNone = 0, ///< Default for no annotation.
  kPublic = 1, ///< Give a visibility-enabled AST public visibility.
  kPackage = 2, ///< Give a visibility-enabled AST package visibility.
  kProtected = 3, ///< Give a visibility-enabled AST protected visibility.
  kPrivate = 4, ///< Give a visibility-enabled AST private visibility.
  kAnnotation, ///< Mark a function as an annotation definition.
  kIntrinsic, ///< The implementation is written in raw LLVM IR.
  kVirtualMethod, ///< The method can be overridden, but a default impl exists.
  kAbstractMethod, ///< The method must be overridden (else type is abstract).
  kFfi, ///< The implementation lives in the corresponding .so/.dll file.
  kConv, ///< The function has a special convention, or a class has a layout.
  kZeroType, ///< A type is not instantiable, and any usage of it is a value.
  kMustUse, ///< A type cannot be discarded automatically (Opt, Res).
  kExtends, ///< Empty "sup" blocks over a class, made in pre-processing (markers).
  kThreadHazard, ///< A type cannot be used safely across threads (Rc).
  kSmartPointer, ///< A type is a smart pointer, and therefore has extra logic.
  kTest, ///< A function is a unit test, and will be in the "tst" directory.
  kCfg, ///< An ast is conditionally enabled, depending on a range of params.
  kVersioned, ///< Version tracking post-stable of functions/classes.
  kLlvmInline, ///< Tell LLVM to try to inline a function when possible.
  kLlvmAlwaysInline, ///< Force LLVM to inline a function always.
  kLlvmNoInline, ///< Prevent LLVM from ever inlining a function.
  kLlvmHot, ///< Mark the function as "hot" for LLVM (called often).
  kLlvmCold, ///< Mark the function as "cold" for LLVM (not called often).
};

namespace spp::analyse::utils::annotation_utils {
  /// Each builtin annotation's function by its fully qualified name, the one
  /// place an annotation is told apart by spelling. Used for casting a fully
  /// qualified symbol name into a fixed annotation enum value.
  SPP_EXP_CMP constexpr auto kBuiltinAnnotationNames = std::to_array<
    Pair<StrView, BuiltinAnnotation>>({
    {"std::annotations::annotation", BuiltinAnnotation::kAnnotation},
    {"std::annotations::intrinsic", BuiltinAnnotation::kIntrinsic},
    {"std::annotations::public", BuiltinAnnotation::kPublic},
    {"std::annotations::package", BuiltinAnnotation::kPackage},
    {"std::annotations::protected", BuiltinAnnotation::kProtected},
    {"std::annotations::private", BuiltinAnnotation::kPrivate},
    {"std::annotations::virtual_method", BuiltinAnnotation::kVirtualMethod},
    {"std::annotations::abstract_method", BuiltinAnnotation::kAbstractMethod},
    {"std::annotations::ffi", BuiltinAnnotation::kFfi},
    {"std::annotations::conv", BuiltinAnnotation::kConv},
    {"std::annotations::zero_type", BuiltinAnnotation::kZeroType},
    {"std::annotations::must_use", BuiltinAnnotation::kMustUse},
    {"std::annotations::extends", BuiltinAnnotation::kExtends},
    {"std::annotations::thread_hazard", BuiltinAnnotation::kThreadHazard},
    {"std::annotations::smart_pointer", BuiltinAnnotation::kSmartPointer},
    {"std::annotations::test", BuiltinAnnotation::kTest},
    {"std::annotations::cfg", BuiltinAnnotation::kCfg},
    {"std::annotations::versioned", BuiltinAnnotation::kVersioned},
    {"std::llvm::inline", BuiltinAnnotation::kLlvmInline},
    {"std::llvm::always_inline", BuiltinAnnotation::kLlvmAlwaysInline},
    {"std::llvm::no_inline", BuiltinAnnotation::kLlvmNoInline},
    {"std::llvm::hot", BuiltinAnnotation::kLlvmHot},
    {"std::llvm::cold", BuiltinAnnotation::kLlvmCold},
  });

  /// Which builtin the annotation function "fq_name" (its fully qualified name)
  /// is, or "kNone". The actual cast mentioned above.
  SPP_EXP_FUN inline auto BuiltinAnnotationOf(
    const StrView fq_name) -> BuiltinAnnotation {
    // Simple string view equality per element, return the first match's value
    // for the key.
    for (auto const &[name, builtin] : kBuiltinAnnotationNames) {
      if (name == fq_name) { return builtin; }
    }

    // No matches => non-existent or custom annotation (once supported). Unknown
    // as a "builtin".
    return BuiltinAnnotation::kNone;
  }
}
