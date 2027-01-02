module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_abi;
import spp.codegen.llvm_abi_signature;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_size;
import spp.codegen.llvm_sym_info;
import spp.utils.types;
import llvm;
import std;

use(spp::codegen, class Abi);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct FunctionPrototypeAst);

/// A convention, named by "!conv" ("!ffi" implies "C"): how a class it is on
/// lays out its fields, and how a function it is on takes its parameters and
/// returns its value. Every convention is one entry in a fixed table
/// ("FindAbi"); the default for a class or function with no "!conv" is "spp",
/// and tuples are always "C". Called "Abi" in the compiler, as a "convention"
/// there is a borrow's ("&", "&mut").
///
/// "packed" (declaration order, no padding) is not an entry yet: a borrow of a
/// packed class's field would still be given its type's "align", which it does
/// not have (see the borrow attributes in "GenerateLlvmDeclaration").
SPP_EXP_CLS class spp::codegen::Abi {
public:
  virtual ~Abi() = default;

  /// The name "!conv" takes.
  SPP_ATTR_NODISCARD virtual auto Name() const -> StrView = 0;

  /// Whether a function declared with it is implemented outside S++, so
  /// only "!ffi" functions may take it, and they may take nothing else.
  SPP_ATTR_NODISCARD virtual auto IsForeign() const -> bool = 0;

  /// The order the convention lays "fields" out in, each by its place in
  /// declaration order. Both what a class is lowered to ("LayOutStruct") and
  /// what it measures as ("SizeOf") go by it.
  SPP_ATTR_NODISCARD virtual auto FieldOrder(
    Vec<codegen::Layout> const &fields) const -> Vec<std::size_t> = 0;

  /// Give "type" its body from "fields", the lowered types of a class's
  /// attributes (or a tuple's elements) in declaration order, recording in
  /// "info" where each declared field ended up. A field that carries no
  /// value is not laid out. A body already set is left alone.
  auto LayOutStruct(
    llvm::StructType &type, Vec<llvm::Type*> const &fields,
    LlvmTypeSymbolInfo &info, LlvmCtx const &ctx) const -> void;

  /// The form a function takes "params" and returns "ret" in ("ret"'s type is
  /// LLVM "void" for no value).
  SPP_ATTR_NODISCARD virtual auto SignatureOf(
    Vec<AbiValue> const &params, AbiValue const &ret,
    llvm::Module const &llvm_mod) const -> AbiSignature = 0;
};

namespace spp::codegen {
  /// The convention "!conv" names "name", or null for none.
  SPP_EXP_FUN auto FindAbi(StrView name) -> Abi const*;

  /// Every convention's name, or only the foreign ones' (or only the others')
  /// if "foreign" says: for the closest match to a misspelt one.
  SPP_EXP_FUN auto AbiNames(Opt<bool> foreign = Nullopt) -> Vec<Str>;

  /// The default convention, for anything with no "!conv".
  SPP_EXP_FUN auto GetSppAbi() -> Abi const&;

  /// The target's C convention: "!ffi", and every tuple.
  SPP_EXP_FUN auto GetCAbi() -> Abi const&;

  /// The convention a class is laid out by: its "!conv", "C" for an "!ffi" one,
  /// else the default.
  SPP_EXP_FUN auto AbiOf(TypeSymbol const &cls) -> Abi const&;

  /// The convention a function is called with: its "!conv", "C" for an "!ffi"
  /// one, else the default.
  SPP_EXP_FUN auto AbiOf(FunctionPrototypeAst const &fn) -> Abi const&;

  /// Extend the small integers "callee", a C function the compiler declares
  /// itself rather than from an "!ffi" one, takes and returns, as the target's
  /// C convention does. "is_signed" is whether they are C's "int" or
  /// "unsigned".
  SPP_EXP_FUN auto AddCExtends(llvm::FunctionCallee callee, bool is_signed) -> void;

  /// The attributes "signature" asks of its declaration "fn", over the ones
  /// every function has ("ApplyFnAttrs"). "EmitAbiCall" puts them on its call.
  SPP_EXP_FUN auto AddAbiAttrs(llvm::Function &fn, AbiSignature const &signature) -> void;

  /// Call "callee", declared as "signature", with the S++ values "args": every
  /// call of a function with a signature is made here. The S++ value it
  /// returns, or null for none.
  SPP_EXP_FUN auto EmitAbiCall(
    llvm::Value *callee, AbiSignature const &signature,
    Vec<llvm::Value*> const &args, Vec<llvm::OperandBundleDef> const &bundles, LlvmCtx &ctx) -> llvm::Value*;

  /// Whether "cls" stands for its one field in C ("!ffi(transparent=true)"),
  /// and whether a value of "ref" does: a borrow is a pointer like any other.
  SPP_EXP_FUN auto IsTransparent(TypeSymbol const &cls) -> bool;
  SPP_EXP_FUN auto IsTransparent(TypeRef const &ref) -> bool;

  /// Why C has no type for a field ("is_field") or a by-value parameter or
  /// return of type "ref", or none if it has: a number, a pointer, a tuple, a
  /// class laid out the C way whose own fields it can hold, or, as a field
  /// only, a fixed array of those.
  SPP_EXP_FUN auto CTypeProblem(
    TypeRef const &ref, bool is_field, ScopeManager const &sm, LlvmCtx const &ctx) -> Opt<StrView>;
}
