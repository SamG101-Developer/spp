module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_dyn;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::codegen, struct LlvmCtx);

/// "dyn" dispatch: a concrete type's vtable for a "dyn" type, its drop
/// helpers' bodies, and reading a slot of one through a "{data, vtable}" pair.
namespace spp::codegen {
  /// The vtable of "concrete" for "dyn w" (both bare), emitted once per module
  /// as a "linkonce_odr" constant the linker keeps one of, and never merged with
  /// another ("is_exactly" compares addresses): "{drop, size, align,
  /// slots..., supertype vtables...}", each slot the copy "dyn_dispatch"
  /// required.
  SPP_EXP_FUN auto DynVtableFor(
    analyse::scopes::TypeRef const &concrete, analyse::scopes::TypeRef const &w, analyse::scopes::ScopeManager const &sm, LlvmCtx *ctx) -> llvm::Constant*;

  /// Read slot "index" of the vtable in "pair" (a "FatPtrType" value), as
  /// a "ty": a method's function past the header, or a header slot
  /// ("dyn_dispatch::kVtableDropSlot", ...).
  SPP_EXP_FUN auto LoadVtableSlot(
    llvm::Value *pair, std::size_t index, llvm::Type *ty, llvm::Twine const &name,
    LlvmCtx *ctx) -> llvm::Value*;

  /// Give the vtable drop helpers declared while this module's code was
  /// emitted ("LlvmCtx::DynDropThunks") their bodies: each destroys a value of
  /// its type in place, through the pointer it is given. Run after the
  /// module's code, where the metadata the drop needs is to hand.
  SPP_EXP_FUN auto EmitDynDropThunks(
    analyse::scopes::ScopeManager *sm, asts::meta::CompilerMetaData *meta, LlvmCtx *ctx) -> void;
}
