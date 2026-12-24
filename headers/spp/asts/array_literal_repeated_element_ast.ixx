module;
#include <spp/macros.hpp>

export module spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.asts.utils.comp_value;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ArrayLiteralRepeatedElementAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// The repeated array literal represents the [0; 3_uz] literal which copies, by
/// bits, the provided element (so it must superimpose Copy), n times into the
/// "Arr[T, n]" type.
SPP_EXP_CLS struct spp::asts::ArrayLiteralRepeatedElementAst final :
  LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(ArrayLiteralRepeatedElementAst);

  /// The opening "[" token.
  Unique<TokenAst> TokL;

  /// The element that will be copied n times.
  Unique<ExpressionAst> Elem;

  /// The ";" separator token.
  Unique<TokenAst> TokSemicolon;

  /// The size of the array (comptime evaluatable). It settles as the array's
  /// type has it: the literal it folds to, or, in a template, the size as
  /// written, for each instantiation to fold.
  utils::CompValue Size;

  /// The closing "]" token.
  Unique<TokenAst> TokR;

  ArrayLiteralRepeatedElementAst(
    decltype(TokL) &&tok_l,
    decltype(Elem) &&elem,
    decltype(TokSemicolon) &&tok_semicolon,
    Shared<ExpressionAst> size,
    decltype(TokR) &&tok_r);

  ~ArrayLiteralRepeatedElementAst() override;

  /// Check the element is equal with the element of the other array, and that
  /// the lengths are equal too.
  SPP_ATTR_NODISCARD auto EqualsArrayLiteralRepeatedElement(
    ArrayLiteralRepeatedElementAst const &other) const -> Ordering override;

  /// Reverse hook to activate the array equality check from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Check the element and size are valid (size must be comp-time evaluatable),
  /// the type must be copyable, and also check the element isn't borrowed.
  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Check the memory integrity of the element, and of the size in its own scope
  /// (a comp-time value, so only read, never moved).
  auto Stage8_CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Use the internal LLVM array type, which is what the standard library's
  /// "Arr" type lowers to anyway, and create the array of values: a constant
  /// array if the element is constant, else stored into a stack slot.
  auto Stage11_CodeGen(
    ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::Value* override;

  /// Resolve the array literal at compile-time. This can only be done if the
  /// element within the array is compile-time evaluatable itself.
  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Create the "Arr[T, n]" type based off the element's type, and the provided
  /// size; and then analyse the type to trigger a generic instantiation.
  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  /// The type ref version of the standard type inference, for internal type
  /// logic which relies on TypeRef instantiations.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Move through the element and size to substitute generics in as they might
  /// contain postfix ops that need to be checked.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

private:
  /// The "Arr[T, n]" type, built and analysed once in stage 7. Rebuilding it
  /// for every "InferType" would analyse its size argument again each time, and
  /// a "case" there opens its scopes again each time.
  Shared<TypeAst> _ArrayType;

  /// Make "_ArrayType", of "size" elements, and settle "Size" as it has it.
  auto _MakeType(
    Shared<TypeAst> elem_type, Unique<ExpressionAst> size,
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Store "llvm_elem" into each of the "n" slots of "llvm_arr" (of type
  /// "llvm_arr_ty") one by one: a few slots, cheaper than a loop.
  static auto _SmallBuild(
    llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr,
    std::size_t n, LlvmCtx &ctx) -> void;

  /// Store "llvm_elem" into each of the "n" slots of "llvm_arr" by a loop:
  /// many slots, where a store each would be one per slot in the IR (70000
  /// of them made 24 MB).
  static auto _LargeBuild(
    llvm::Value *llvm_elem, llvm::ArrayType *llvm_arr_ty, llvm::Value *llvm_arr,
    std::size_t n, LlvmCtx &ctx) -> void;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::ArrayLiteralRepeatedElementAst)
