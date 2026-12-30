module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_layout;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, struct TypeRef);

namespace spp::codegen {
  /// Apply the S++ layout convention to a struct's field types. Like Rust's,
  /// it re-orders the members to minimise padding and so the overall object
  /// size. Returns the sorted types, and an index map for the class prototype.
  SPP_EXP_FUN auto SortMembersForSppLayout(
    Vec<llvm::Type*> const &field_types, LlvmCtx const &ctx)
    -> Pair<Vec<llvm::Type*>, Map<std::size_t, std::size_t>>;

  /// The address of part "index" of the "owner" value at "ptr": an array's
  /// element, indexed through the array itself (the leading zero steps over the
  /// pointer); or a struct's (tuple's, class's) field by declaration index,
  /// where the layout put it ("LayoutOf").
  SPP_EXP_FUN auto EmitPartPtr(
    TypeRef const &owner, llvm::Value *ptr, std::size_t index, bool is_array, llvm::Twine const &label,
    LlvmCtx &ctx) -> llvm::Value*;
}
