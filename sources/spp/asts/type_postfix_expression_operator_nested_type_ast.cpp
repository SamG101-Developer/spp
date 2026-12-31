module;
#include <spp/macros.hpp>

module spp.asts.type_postfix_expression_operator_nested_type_ast;
import spp.asts.ast;
import spp.asts.identifier_ast;
import spp.asts.type_identifier_ast;
import spp.asts.type_postfix_expression_operator_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::TypePostfixExpressionOperatorNestedTypeAst::TypePostfixExpressionOperatorNestedTypeAst(
  const lex::Token tok_sep,
  decltype(Name) name) :
  TokSep(tok_sep.Or(lex::SppTokenType::TK_DOUBLE_COLON)),
  Name(std::move(name)) {
}

spp::asts::TypePostfixExpressionOperatorNestedTypeAst::~TypePostfixExpressionOperatorNestedTypeAst() = default;

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::EqualsNestedType(
  TypePostfixExpressionOperatorNestedTypeAst const &other) const -> Ordering {
  // Equality is based on the internal name.
  return *Name <=> *other.Name;
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::Equals(
  const TypePostfixExpressionOperatorAst &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsNestedType(*this);
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::PosStart() const -> std::size_t {
  // Use the "::" token.
  return TokSep.PosStart();
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::PosEnd() const -> std::size_t {
  // Use the name.
  return Name->PosEnd();
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<TypePostfixExpressionOperatorNestedTypeAst>(
    TokSep,
    AstCloneShared(Name));
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(TokSep.Text());
  SPP_STRING_APPEND(Name);
  SPP_STRING_END;
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::NsPartsInto(
  Vec<IdentifierAst const*>&) const -> void {
}

auto spp::asts::TypePostfixExpressionOperatorNestedTypeAst::TypePartsInto(
  Vec<TypeIdentifierAst const*> &out) const -> void {
  out.emplace_back(Name.get());
}

SPP_MOD_END
