module;
#include <spp/macros.hpp>

export module spp.codegen.LlvmMaterialize;
import spp.codegen.llvm_ctx;
import llvm;

use(spp::analyse::scopes, class ScopeManager);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::asts, struct ExpressionAst);

namespace spp::codegen {
  /// The address of the place an expression names: a variable's (or a "cmp"
  /// global's) storage, a field's ("a.b"), what a borrow "x@" points at. Anything
  /// else (a call result, a literal) is generated into a stack slot of its own,
  /// whose address is handed out. What an assignment writes to.
  SPP_EXP_FUN auto LlvmPlaceAddr(
    ExpressionAst &ast, ScopeManager *sm, CompilerMetaData *meta,
    LlvmCtx *ctx) -> llvm::Value*;

  /// The address a borrow of an expression lowers to: an expression that is
  /// already a borrow is its own (a re-borrow, a forwarding call's result);
  /// anything else, its place's ("LlvmPlaceAddr").
  SPP_EXP_FUN auto LlvmAddrOf(
    ExpressionAst &ast, ScopeManager *sm, CompilerMetaData *meta,
    LlvmCtx *ctx) -> llvm::Value*;
}
