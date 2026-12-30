module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.type_postfix_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.member_lookup;
import spp.analyse.utils.on_demand;
import spp.analyse.utils.sup_attachment;
import spp.analyse.utils.type_resolution;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_operator_ast;
import spp.asts.type_postfix_expression_operator_nested_type_ast;
import spp.asts.type_unary_expression_ast;
import spp.asts.type_unary_expression_operator_borrow_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::TypePostfixExpressionAst::TypePostfixExpressionAst(
  decltype(Lhs) lhs,
  decltype(TokOp) tok_op) :
  Lhs(std::move(lhs)),
  TokOp(std::move(tok_op)) {
}

spp::asts::TypePostfixExpressionAst::~TypePostfixExpressionAst() = default;

auto spp::asts::TypePostfixExpressionAst::EqualsTypePostfixExpression(
  TypePostfixExpressionAst const &other) const -> Ordering {
  // Check the lhs and operator are the same.
  if (*Lhs == *other.Lhs and *TokOp == *other.TokOp) {
    return Ordering::equal;
  }
  return Ordering::less;
}

auto spp::asts::TypePostfixExpressionAst::Equals(
  const ExpressionAst &other) const -> Ordering {
  // Double dispatch to the appropriate equals method.
  return other.EqualsTypePostfixExpression(*this);
}

auto spp::asts::TypePostfixExpressionAst::PosStart() const -> std::size_t {
  // Use the lhs, unless this replaces a written type.
  if (_HasSourceSpan()) { return _SpanStart; }
  return Lhs->PosStart();
}

auto spp::asts::TypePostfixExpressionAst::PosEnd() const -> std::size_t {
  // Use the operator, unless this replaces a written type.
  if (_HasSourceSpan()) { return _SpanEnd; }
  return TokOp->PosEnd();
}

auto spp::asts::TypePostfixExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto t = MakeUnique<TypePostfixExpressionAst>(AstClone(Lhs), AstClone(TokOp));
  CopyTypeStateTo(*t);
  return t;
}

auto spp::asts::TypePostfixExpressionAst::CloneShared() const -> Shared<Ast> {
  auto t = MakeShared<TypePostfixExpressionAst>(AstClone(Lhs), AstClone(TokOp));
  CopyTypeStateTo(*t);
  return t;
}

auto spp::asts::TypePostfixExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Lhs);
  SPP_STRING_APPEND(TokOp);
  SPP_STRING_END;
}

auto spp::asts::TypePostfixExpressionAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  IMPORT_UTILS;

  // Move through the left-hand-side type.
  const auto lhs_type_sym = _LhsSymbol(sm, meta);

  // Check there is only 1 target field on the lhs at the
  // highest level. A method's "$" mock is declared once
  // per "sup" block its overloads are written in, and each
  // is given all the overloads, so any one of them will do.
  const auto op_nested = TokOp->As<TypePostfixExpressionOperatorNestedTypeAst>();
  if (lhs_type_sym->LinkedScope->FindHeadSymbol(*op_nested->Name, true) == nullptr) {
    // Declared in a block that is not attached, or whose header names a value.
    if (not on_demand::CanReadSups()) { on_demand::WaitForReading(); }
    sup_attachment::QueryHeadersFor(*lhs_type_sym->LinkedScope, *op_nested->Name, sm, meta);
  }
  if (not op_nested->Name->IsCompilerGeneratedType()) {
    member_lookup::RaiseIfAmbiguous(
      member_lookup::ClosestScopes(member_lookup::ScopesDeclaringType(*lhs_type_sym->LinkedScope, *op_nested->Name)),
      *op_nested->Name);
  }

  // Ensure the type exists on the "lhs" part.
  const auto _meta_guard = MetaGuard(meta);
  meta.TypeAnalysisTypeScope = lhs_type_sym->LinkedScope;
  op_nested->Name->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::TypePostfixExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  return _NestedSymbol(sm, meta)->FqName();
}

auto spp::asts::TypePostfixExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  // Read here.
  return TypeRef::Of(*_NestedSymbol(sm, meta), *sm.CurrentScope);
}

auto spp::asts::TypePostfixExpressionAst::_NestedSymbol(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeSymbol* {
  // The nested type the left-hand side's scope declares ("A::B"). The left-hand
  // side analysed again only checks it, once resolved.
  IMPORT_UTILS;
  const auto op_nested = TokOp->As<TypePostfixExpressionOperatorNestedTypeAst>();
  return member_lookup::FindTypeSymbolOrError(*_LhsSymbol(sm, meta)->LinkedScope, *op_nested->Name, true);
}

auto spp::asts::TypePostfixExpressionAst::_LhsSymbol(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeSymbol* {
  // Only the last part of a path is named without its arguments
  // ("Hd[U32]::In" is "In" of the instance "Hd[U32]").
  const auto _meta_guard = MetaGuard(meta);
  meta.SkipTypeAnalysisGnChecks = false;
  Lhs->Stage7_AnalyseSemantics(sm, meta);
  return Lhs->InferTypeRef(sm, meta).Symbol;
}

auto spp::asts::TypePostfixExpressionAst::IsNeverType() const noexcept -> bool {
  return false;
}

auto spp::asts::TypePostfixExpressionAst::LastTypePart() const -> TypeIdentifierAst const* {
  // The operator's part (if any) is appended last; otherwise the final part comes from the lhs.
  if (auto const *op_part = std::as_const(*TokOp).LastTypePart()) { return op_part; }
  return std::as_const(*Lhs).LastTypePart();
}

auto spp::asts::TypePostfixExpressionAst::LastTypePart() -> TypeIdentifierAst* {
  if (auto *op_part = TokOp->LastTypePart()) { return op_part; }
  return Lhs->LastTypePart();
}

auto spp::asts::TypePostfixExpressionAst::WithoutGns() const -> Shared<TypeAst> {
  // Use cache if available.
  if (not _CachedWithoutGns) {
    const auto rhs = TokOp->As<TypePostfixExpressionOperatorNestedTypeAst>();
    auto new_rhs = MakeUnique<TypePostfixExpressionOperatorNestedTypeAst>(
      nullptr, shared_cast<TypeIdentifierAst>(rhs->Name->WithoutGns()));
    _CachedWithoutGns = MakeShared<TypePostfixExpressionAst>(AstClone(Lhs), std::move(new_rhs));
  }
  return _CachedWithoutGns;
}

auto spp::asts::TypePostfixExpressionAst::NsPartsInto(
  Vec<IdentifierAst const*> &out) const -> void {
  // Both sides append into the caller's buffer, so a chain of any depth is one allocation.
  std::as_const(*Lhs).NsPartsInto(out);
  std::as_const(*TokOp).NsPartsInto(out);
}

auto spp::asts::TypePostfixExpressionAst::TypePartsInto(
  Vec<TypeIdentifierAst const*> &out) const -> void {
  // Both sides append into the caller's buffer, so a chain of any depth is one allocation.
  std::as_const(*Lhs).TypePartsInto(out);
  std::as_const(*TokOp).TypePartsInto(out);
}

SPP_MOD_END
