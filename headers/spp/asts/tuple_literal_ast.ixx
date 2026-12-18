module;
#include <spp/macros.hpp>

export module spp.asts.tuple_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(TupleLiteralAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// The tuple literal represents a fixed number of elements of possibly different
/// types, such as "(1, true)". This maps to the "Tup[...]" type, and lowers to
/// an LLVM struct of the element types.
SPP_EXP_CLS struct spp::asts::TupleLiteralAst final : LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(TupleLiteralAst);

  /// The "(" token that starts the tuple literal.
  Unique<TokenAst> TokL;

  /// The elements of the tuple literal.
  Vec<Unique<ExpressionAst>> Elems;

  /// The ")" token that ends the tuple literal.
  Unique<TokenAst> TokR;

  TupleLiteralAst(
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elements,
    decltype(TokR) &&tok_r);

  ~TupleLiteralAst() override;

  /// Check each element is equal with the corresponding element of the other
  /// tuple, after a length check.
  SPP_ATTR_NODISCARD auto EqualsTupleLiteral(
    TupleLiteralAst const &other) const -> Ordering override;

  /// Reverse hook to activate the tuple equality check from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Expand each spread of a closed tuple into its elements, then analyse each
  /// element, check it is a valid expression ast, and not borrowed. Then
  /// instantiate the generic tuple type that's been created.
  auto Stage7_AnalyseSemantics(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Check the memory status of the temporaries spread elements are read off,
  /// and of every symbol going into the tuple, to check that they're
  /// initialised etc, and able to be "moved" or copied.
  auto Stage8_CheckMemory(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Use the LLVM struct of the element types, which is what the "Tup" type
  /// lowers to, and create the tuple of values: a constant struct if every
  /// element is constant, else built in a stack slot. An element carrying no
  /// value ("Void") takes no field, but is still generated.
  auto Stage11_CodeGen(
    ScopeManager *sm, CompilerMetaData *meta,
    LlvmCtx *ctx) -> llvm::Value* override;

  /// Resolve the tuple literal at compile-time. This can only be done if each
  /// of the elements within the tuple is compile-time evaluatable themselves.
  auto EvaluateCompTime(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Create the "Tup[...]" type based off the elements' types (a spread's pack
  /// giving several), and then analyse the type to trigger a generic
  /// instantiation.
  auto InferType(
    ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  /// The type ref version of the standard type inference, for internal type
  /// logic which relies on TypeRef instantiations.
  auto InferTypeRef(
    ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  /// Move through the elements to substitute generics in as they might contain
  /// postfix ops that need to be checked. A spread of a comp pack becomes the
  /// elements of the tuple it is bound to.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

  /// Tuples can be used in a runtime default context, only if all of the
  /// elements are allowed to be used in a runtime default context.
  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

  /// The types one element adds to "out": a spread moved from adds
  /// its pack's, anything else its own ("_ElementTypes" per element).
  static auto AppendElementTypes(
    Vec<Shared<TypeAst>> &out, ExpressionAst &elem, ScopeManager *sm, CompilerMetaData *meta,
    bool strip_conventions = false) -> void;

private:
  /// The type, built and analysed once in stage 7. Rebuilding it for every
  /// "InferType" analysed it again each time, codegen included, and re-decided
  /// it in whatever context the caller happened to be in.
  Shared<TypeAst> _InferredType;

  /// A spread element that is no place ("(..g())") evaluated once, into a
  /// temporary its elements are read off (made before the elements).
  Vec<Unique<LetStatementInitializedAst>> _SpreadTemps;

  /// Build and analyse the type from the elements. Stage 7 caches the result
  /// into the "_InferredType" field.
  auto _BuildType(
    ScopeManager *sm, CompilerMetaData *meta) const -> Shared<TypeAst>;

  /// The types of these elements, which is used by "_BuildType" when creating
  /// the type to cache or return (like for the type inference methods).
  static auto _ElementTypes(
    Span<Unique<ExpressionAst> const> elems, ScopeManager *sm, CompilerMetaData *meta) -> Vec<Shared<TypeAst>>;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::TupleLiteralAst)
