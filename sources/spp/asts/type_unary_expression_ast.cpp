module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.type_unary_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.type_resolution;
import spp.asts.convention_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_unary_expression_operator_ast;
import spp.asts.type_unary_expression_operator_borrow_ast;
import spp.asts.type_unary_expression_operator_namespace_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::TypeUnaryExpressionAst::TypeUnaryExpressionAst(
  decltype(Op) op,
  decltype(Rhs) rhs) :
  Op(std::move(op)),
  Rhs(std::move(rhs)) {
}

spp::asts::TypeUnaryExpressionAst::~TypeUnaryExpressionAst() = default;

auto spp::asts::TypeUnaryExpressionAst::operator<=>(
  TypeUnaryExpressionAst const &other) const -> Ordering {
  return EqualsTypeUnaryExpression(other);
}

auto spp::asts::TypeUnaryExpressionAst::operator==(
  TypeUnaryExpressionAst const &other) const -> bool {
  return EqualsTypeUnaryExpression(other) == Ordering::equal;
}

auto spp::asts::TypeUnaryExpressionAst::EqualsTypeUnaryExpression(
  TypeUnaryExpressionAst const &other) const -> Ordering {
  // Equality is based on the operator and rhs.
  return *Op == *other.Op and *Rhs == *other.Rhs ? Ordering::equal : Ordering::less;
}

auto spp::asts::TypeUnaryExpressionAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsTypeUnaryExpression(*this);
}

auto spp::asts::TypeUnaryExpressionAst::PosStart() const -> std::size_t {
  // Use the operator, unless this replaces a written type.
  if (_HasSourceSpan) { return _SpanStart; }
  return Op->PosStart();
}

auto spp::asts::TypeUnaryExpressionAst::PosEnd() const -> std::size_t {
  // Use the rhs, unless this replaces a written type.
  if (_HasSourceSpan) { return _SpanEnd; }
  return Rhs->PosEnd();
}

auto spp::asts::TypeUnaryExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto t = MakeUnique<TypeUnaryExpressionAst>(Op, AstCloneShared(Rhs));
  _CopyStateTo(*t);
  return t;
}

auto spp::asts::TypeUnaryExpressionAst::CloneShared() const -> Shared<Ast> {
  auto t = MakeShared<TypeUnaryExpressionAst>(Op, AstCloneShared(Rhs));
  _CopyStateTo(*t);
  return t;
}

auto spp::asts::TypeUnaryExpressionAst::_CopyStateTo(TypeUnaryExpressionAst &t) const -> void {
  t._StampedTypeId = _StampedTypeId;
  CopySourceSpanTo(t);
}

auto spp::asts::TypeUnaryExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Op);
  SPP_STRING_APPEND(Rhs);
  SPP_STRING_END;
}

auto spp::asts::TypeUnaryExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *meta) -> void {
  IMPORT_UTILS;
  // Analyse the RHS type.
  if (const auto op_ns = Op->To<TypeUnaryExpressionOperatorNamespaceAst>()) {
    const auto tm = sm->NewManagerAt(
      meta->TypeAnalysisTypeScope ? meta->TypeAnalysisTypeScope : sm->CurrentScope);
    const auto type_scope = member_lookup::FindNsSymbolOrError(
      *tm.CurrentScope, *op_ns->Ns)->LinkedScope;
    const auto _meta_guard = MetaGuard(meta);
    meta->TypeAnalysisTypeScope = type_scope;
    Rhs->Stage7_AnalyseSemantics(sm, meta);
  }
  else {
    const auto _meta_guard = MetaGuard(meta);
    meta->TypeHeldIndirectly = Op->To<TypeUnaryExpressionOperatorBorrowAst>() != nullptr;
    Rhs->Stage7_AnalyseSemantics(sm, meta);
  }
}

auto spp::asts::TypeUnaryExpressionAst::InferType(
  ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> {
  // Infer the RHS type.
  const auto type_scope = meta->TypeAnalysisTypeScope ? meta->TypeAnalysisTypeScope : sm->CurrentScope;
  const auto type_sym = type_scope->FindTypeSymbol(this);
  return type_sym->FqName()->WithConvention(AstClone(GetConvention()));
}

auto spp::asts::TypeUnaryExpressionAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *meta) -> TypeRef {
  // The symbol this type finds, read here, held as written ("&T") and by value otherwise.
  const auto type_scope = meta->TypeAnalysisTypeScope ? meta->TypeAnalysisTypeScope : sm->CurrentScope;
  const auto type_sym = type_scope->FindTypeSymbol(this);
  if (type_sym == nullptr) { return TypeRef(); }
  const auto conv = GetConvention();
  return TypeRef::Of(*type_sym, *sm->CurrentScope, conv != nullptr ? conv->Tag() : ConventionTag::MOV);
}

auto spp::asts::TypeUnaryExpressionAst::IsNeverType() const noexcept -> bool {
  // A namespace only qualifies the name, so "std::never::Never"
  // is "!" when its name is; a borrow of "!" is a real value.
  return Op->To<TypeUnaryExpressionOperatorNamespaceAst>() and Rhs->IsNeverType();
}

auto spp::asts::TypeUnaryExpressionAst::IsSelfType() const noexcept -> bool {
  // Allow for &Self to be considered "Self".
  return Op->To<TypeUnaryExpressionOperatorBorrowAst>() and Rhs->IsSelfType();
}

auto spp::asts::TypeUnaryExpressionAst::NsParts() const -> Vec<IdentifierAst const*> {
  auto parts = Vec<IdentifierAst const*>();
  NsPartsInto(parts);
  return parts;
}

auto spp::asts::TypeUnaryExpressionAst::NsParts() -> Vec<IdentifierAst*> {
  auto parts = Op->NsParts();
  parts.append_range(Rhs->NsParts());
  return parts;
}

auto spp::asts::TypeUnaryExpressionAst::TypeParts() const -> Vec<TypeIdentifierAst const*> {
  auto parts = Vec<TypeIdentifierAst const*>();
  TypePartsInto(parts);
  return parts;
}

auto spp::asts::TypeUnaryExpressionAst::TypeParts() -> Vec<TypeIdentifierAst*> {
  auto parts = Op->TypeParts();
  parts.append_range(Rhs->TypeParts());
  return parts;
}

auto spp::asts::TypeUnaryExpressionAst::LastTypePart() const -> TypeIdentifierAst const* {
  // Unary operators (namespace, borrow) contribute
  // no type parts, so the final part is always the
  // rhs's.
  return std::as_const(*Rhs).LastTypePart();
}

auto spp::asts::TypeUnaryExpressionAst::LastTypePart() -> TypeIdentifierAst* {
  return Rhs->LastTypePart();
}

auto spp::asts::TypeUnaryExpressionAst::WithoutConvention() const -> Shared<const TypeAst> {
  if (Op->To<TypeUnaryExpressionOperatorBorrowAst>() != nullptr) {
    return Rhs;
  }
  return shared_from_this();
}

auto spp::asts::TypeUnaryExpressionAst::GetConvention() const -> ConventionAst* {
  if (const auto op_borrow = Op->To<TypeUnaryExpressionOperatorBorrowAst>()) {
    return op_borrow->Conv.get();
  }
  return nullptr;
}

auto spp::asts::TypeUnaryExpressionAst::WithConvention(
  Unique<ConventionAst> &&conv) const -> Shared<TypeAst> {
  auto result = [&]() -> Shared<TypeAst> {
    if (conv == nullptr and Op->To<TypeUnaryExpressionOperatorBorrowAst>() != nullptr) {
      // Remove the convention
      return Rhs;
    }
    if (conv == nullptr) {
      return MakeShared<TypeUnaryExpressionAst>(Op, Rhs);
    }
    if (Op->To<TypeUnaryExpressionOperatorBorrowAst>() != nullptr) {
      return MakeShared<TypeUnaryExpressionAst>(
        MakeUnique<TypeUnaryExpressionOperatorBorrowAst>(std::move(conv)),
        Rhs);
    }
    auto inner = MakeShared<TypeUnaryExpressionAst>(Op, Rhs);
    inner->StampTypeId(_StampedTypeId);
    return MakeShared<TypeUnaryExpressionAst>(
      MakeUnique<TypeUnaryExpressionOperatorBorrowAst>(std::move(conv)),
      std::move(inner));
  }();

  // A node rebuilt in place of this one names the same symbol, so it keeps the written identity; a lookup reads the outermost
  // node's first. "Rhs" handed back as it is carries its own.
  if (result != Rhs) { result->StampTypeId(_StampedTypeId); }

  // A type rebuilt in place of a written one keeps pointing at
  // what was written, whatever convention it is given. "Rhs" is
  // shared with this type, so it is copied before being marked.
  if (not _HasSourceSpan) { return result; }
  if (result == Rhs) { result = AstCloneShared(Rhs); }
  CopySourceSpanTo(*result);
  return result;
}

auto spp::asts::TypeUnaryExpressionAst::WithoutGns() const -> Shared<TypeAst> {
  if (not _CachedWithoutGns) {
    _CachedWithoutGns = MakeShared<TypeUnaryExpressionAst>(Op, Rhs->WithoutGns());
  }
  return _CachedWithoutGns;
}

auto spp::asts::TypeUnaryExpressionAst::IsCompilerGeneratedType() const -> bool {
  // Move into the rhs, ie for the type
  // "std::annotations::$Public", it moves to
  // the next part.
  return Rhs->IsCompilerGeneratedType();
}

auto spp::asts::TypeUnaryExpressionAst::NsPartsInto(
  Vec<IdentifierAst const*> &out) const -> void {
  // Both sides append into the caller's buffer, so
  // a chain of any depth is one allocation.
  std::as_const(*Op).NsPartsInto(out);
  std::as_const(*Rhs).NsPartsInto(out);
}

auto spp::asts::TypeUnaryExpressionAst::TypePartsInto(
  Vec<TypeIdentifierAst const*> &out) const -> void {
  // Both sides append into the caller's buffer, so
  // a chain of any depth is one allocation.
  std::as_const(*Op).TypePartsInto(out);
  std::as_const(*Rhs).TypePartsInto(out);
}

SPP_MOD_END
