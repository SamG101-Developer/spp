module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_type;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_sym_info;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct TypeAst);

namespace spp::codegen {
  /// Lower the type owned by the "scope", filling the LLVM type information on
  /// the scopes "LinkedTypeSymbol". Taking the scope rather than a class
  /// prototype is needed for generic instantiations; the symbols "type" still
  /// names the template it instantiates, rather than targeting the actual
  /// generic instantiation.
  SPP_EXP_FUN auto RegisterLlvmTypeInfo(
    Scope const &scope, ScopeManager const &sm, LlvmCtx const &ctx) -> void;

  /// The LLVM type representation, of a resolved S++ type: a borrow is the
  /// opaque pointer type (whatever it borrows, as in modern LLVM convention),
  /// a borrow of a "dyn" type the pair "FatPtrType", and anything else its
  /// symbol's type.
  SPP_EXP_FUN auto GetLlvmTypeOf(
    TypeRef const &ref, LlvmCtx const &ctx) -> llvm::Type*;

  /// How a type is laid out (a borrow's, of what it borrows): its LLVM type and
  /// where its fields are, laid out now if nothing has yet. A type with no
  /// layout (a template, or one still being laid out) is an internal error.
  SPP_EXP_FUN auto LayoutOf(
    TypeRef const &ref, LlvmCtx const &ctx) -> LlvmTypeSymbolInfo const&;

  /// The two-pointer pair every fat pointer lowers to: a borrow of a "dyn"
  /// type ("&dyn W", "{data, vtable}"), a "Fun*" type or closure ("{fn, env}"),
  /// and a "Generated" value.
  SPP_EXP_FUN auto FatPtrType(LlvmCtx const &ctx) -> llvm::StructType*;

  /// Ensure the provided type symbol has its LLVM type information registered
  /// all the way down its field types (so that the actual struct size is known
  /// and DataLayout is valid. This is needed when pre-codegen does something
  /// that is not in scope walk order, or a generic instantiation.
  SPP_EXP_FUN auto EnsureLlvmTypeComplete(
    TypeSymbol const &type_sym, ScopeManager const &sm,
    LlvmCtx const &ctx) -> void;

  /// Whether a value of this lowered type has any runtime value representation
  /// at all: no type (a statement's "value") or llvm's "void". "Void" is not
  /// one: it is the empty struct ("VoidStructType"), which is stored, loaded
  /// and laid out like any other type. Types that match here means there is
  /// nothing to store, load, or hand off to a phi.
  SPP_EXP_FUN auto IsValuelessType(llvm::Type const *type) -> bool;

  /// "Void", lowered: the literal empty struct "{}". A zero-sized type with one
  /// value, so a "Void" place has an address, a "Void" value can be stored, and
  /// an aggregate or array of them is laid out with no storage for them. Only a
  /// function's return is declared llvm "void" ("DeclaredReturnType").
  SPP_EXP_FUN auto VoidStructType(LlvmCtx const &ctx) -> llvm::StructType*;

  /// The one "Void" value: the constant "{}". What a call to a function that
  /// returns "Void" yields, so every "Void" value has the one representation.
  SPP_EXP_FUN auto VoidStructValue(LlvmCtx const &ctx) -> llvm::Constant*;

  /// The return type a function is declared with for "type", its lowered S++
  /// return type: llvm "void" for "Void" (so a "Void" function is C's "void"
  /// function), else "type".
  SPP_EXP_FUN auto DeclaredReturnType(llvm::Type *type, LlvmCtx const &ctx) -> llvm::Type*;
}
