module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.inner_scope_ast;
import spp.asts.class_member_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.statement_ast;
import spp.asts.sup_member_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, Ast);

SPP_MOD_BEGIN
template <typename T>
auto spp::asts::InnerScopeAst<T>::NewEmpty() -> Unique<InnerScopeAst> {
  return MakeUnique<InnerScopeAst>(
    nullptr, decltype(Members)(), nullptr);
}

template <typename T>
spp::asts::InnerScopeAst<T>::InnerScopeAst() :
  TokL(nullptr),
  Members(),
  TokR(nullptr) {
}

template <typename T>
spp::asts::InnerScopeAst<T>::InnerScopeAst(
  const lex::Token tok_l,
  decltype(Members) &&members,
  const lex::Token tok_r) :
  TokL(tok_l),
  Members(std::move(members)),
  TokR(tok_r) {
}

template <typename T>
spp::asts::InnerScopeAst<T>::~InnerScopeAst() = default;

template <typename T>
auto spp::asts::InnerScopeAst<T>::PosStart() const -> std::size_t {
  // Use the "{" token.
  return TokL.PosStart();
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::PosEnd() const -> std::size_t {
  // Use the "}" token.
  return TokR.PosEnd();
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<InnerScopeAst>(
    TokL, AstCloneVec(Members), TokR);
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::FinalMember() const -> Site {
  if (not Members.empty()) { return Site(Members.back()->template To<Ast>()); }
  return TokR != nullptr ? Site(TokR) : Site();
}

CLANG_STRICT_TEMPLATE_FULLY_QUALIFIED_INSTANTIATION
template struct spp::asts::InnerScopeAst<spp::Unique<Ast>>;
SPP_MOD_END
