module;
#include <spp/macros.hpp>

export module spp.asts.type_ast;
import spp.analyse.scopes.type_key;
import spp.asts.primary_expression_ast;
import spp.asts.mixins.abstract_type_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(TypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct TypeRef);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::asts, struct ConventionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeIdentifierAst);
use(spp::asts, struct TypePostfixExpressionAst);
use(spp::asts, struct TypeUnaryExpressionAst);
use_alias(spp::analyse::scopes, TypeId);

/// The base class for all type asts.
SPP_EXP_CLS struct spp::asts::TypeAst :
  PrimaryExpressionAst,
  mixins::AbstractTypeAst,
  EnableLocalSharedFromThis<TypeAst> {
  SPP_GCC_VTABLE_FIX

  TypeAst();

  ~TypeAst() override;

  SPP_ATTR_NODISCARD virtual auto IsTypeIdentifier() const noexcept -> bool {
    return false;
  }

  SPP_ATTR_NODISCARD virtual auto IsSelfType() const noexcept -> bool {
    return false;
  }

  /// A type written inside an expression (the "A" of "A::new()", a call's type arguments) is read by its identity
  /// ("type_resolution::ReadType"), as a declaration's types are, whatever kind of type it is.
  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

  /// A clone of this type with "arg_group" on its right-most part,
  /// keeping what was written (its span, written and pack-position
  /// flags) but no stamp: different arguments make a different type.
  SPP_ATTR_NODISCARD auto WithGns(
    Unique<GenericArgumentGroupAst> &&arg_group) const -> Shared<TypeAst> override;

  /// The identity this type resolved to where it was written
  /// ("NameTypeIdOf"), if it was resolved there
  /// ("TypeSymbol::FqName" writes it into the names it hands out). A
  /// lookup of it reads that identity through the scope asking
  /// ("Scope::FindBoundTypeSymbolById"), instead of resolving the spelling
  /// again there - which binds a caller's "T" to a callee's
  /// parameter of the same name.
  SPP_ATTR_NODISCARD auto StampedTypeId() const noexcept -> TypeId {
    return _StampedTypeId;
  }

  /// Record the identity this type resolved to where it is
  /// written; see "StampedTypeId".
  auto StampTypeId(const TypeId id) const noexcept -> void {
    _StampedTypeId = id;
  }

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;

  /// The symbol this type names where types are being analysed
  /// ("_AnalysisScope"), read here and held with its written
  /// convention. A nested type finds its own ("TypePostfixExpressionAst").
  auto InferType(ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  /// A type has no convention unless it is a borrow
  /// ("TypeUnaryExpressionAst" overrides these).
  SPP_ATTR_NODISCARD auto WithoutConvention() const -> Shared<const TypeAst> override;

  SPP_ATTR_NODISCARD auto GetConvention() const -> ConventionAst* override;

  /// This type, borrowed by "conv" (a copy of it when null).
  SPP_ATTR_NODISCARD auto WithConvention(Unique<ConventionAst> &&conv) const -> Shared<TypeAst> override;

  /// Whether the last part is compiler generated (a plain name
  /// reads its own spelling).
  SPP_ATTR_NODISCARD auto IsCompilerGeneratedType() const -> bool override;

  auto Stage11_CodeGen(
    ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* override;

  /// A type written as a value is a zero type's one value ("None"),
  /// so it is resolved and generated as the object initializer of
  /// itself it stands for.
  auto EvaluateCompTime(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// A copy of this type that reports "written"'s source span as
  /// its own position. For a type rebuilt from its symbol (a
  /// qualified name, an alias's target, a bound generic) that
  /// replaces one written in source, so errors point at what was
  /// written rather than at the declaration. A copy, because the
  /// rebuilt type may be shared by every use of the symbol. A
  /// written type with no real span leaves the copy unstamped.
  SPP_ATTR_NODISCARD auto WithSourceSpanOf(
    TypeAst const &written) const -> Shared<TypeAst>;

  /// A copy of this type that errors point at @p site, such as the
  /// expression the type was inferred from ("1" for "S32"). Unlike
  /// "WithSourceSpanOf", it keeps this type's own spelling.
  SPP_ATTR_NODISCARD auto WithSourceSpanAt(
    Ast const &site) const -> Shared<TypeAst>;

  /// "WithSourceSpanOf" for a type the caller gives up: stamped in
  /// place when nothing else holds it (a type "TypeAstOf" just
  /// built), and copied otherwise (a symbol's cached "FqName").
  SPP_ATTR_NODISCARD static auto WithSourceSpanOf(
    Shared<TypeAst> &&type, TypeAst const &written) -> Shared<TypeAst>;

  /// "WithSourceSpanAt" for a type the caller gives up; see the
  /// "WithSourceSpanOf" overload above.
  SPP_ATTR_NODISCARD static auto WithSourceSpanAt(
    Shared<TypeAst> &&type, Ast const &site) -> Shared<TypeAst>;

  /// "WithSourceSpanAt", only for a type with no span of its own (one made by analysis, like a call's return type),
  /// so an error pointing at it points at "site" rather than into generated code; one that has a span keeps it.
  SPP_ATTR_NODISCARD static auto WithSourceSpanAtIfNone(
    Shared<TypeAst> &&type, Ast const &site) -> Shared<TypeAst>;

  /// The text of the type written in source that this one was
  /// rebuilt from (see "WithSourceSpanOf"), for error messages
  /// to show beside the rebuilt, qualified form. Empty when this
  /// type replaced nothing written.
  SPP_ATTR_NODISCARD auto WrittenText() const -> Str const& {
    return _WrittenText;
  }

protected:
  /// Where a type is resolved: the scope a qualified name is being
  /// analysed in ("TypeAnalysisTypeScope"), else the current one.
  SPP_ATTR_NODISCARD static auto _AnalysisScope(ScopeManager const *sm, CompilerMetaData const *meta) -> Scope*;

  mutable Shared<TypeAst> _CachedWithoutGns;
  mutable TypeId _StampedTypeId = nullptr;

  /// The span this type reports as its position, in place of its
  /// parts', when set ("_HasSourceSpan"); see "WithSourceSpanOf".
  std::size_t _SpanStart = 0;
  std::size_t _SpanEnd = 0;

  /// Whether a span is set: it is only set to a real one (a start
  /// past 0, an end past the start).
  SPP_ATTR_NODISCARD auto _HasSourceSpan() const -> bool { return _SpanEnd != 0; }

  /// The text this type replaced in source; see "WrittenText".
  Str _WrittenText;

  /// Carry the span override, and the written text, onto a
  /// clone of this type.
  /// Carry the written identity and the span onto a clone of this type.
  auto CopyTypeStateTo(TypeAst &clone) const -> void {
    clone._StampedTypeId = _StampedTypeId;
    CopySourceSpanTo(clone);
  }

  auto CopySourceSpanTo(TypeAst &clone) const -> void {
    clone._SpanStart = _SpanStart;
    clone._SpanEnd = _SpanEnd;
    clone._WrittenText = _WrittenText;
  }
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::TypeAst)
