module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.inner_scope_ast;
import spp.asts.class_member_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.statement_ast;
import spp.asts.sup_member_ast;
import spp.asts.token_ast;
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
  decltype(TokL) &&tok_l,
  decltype(Members) &&members,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Members(std::move(members)),
  TokR(std::move(tok_r)) {
}

template <typename T>
spp::asts::InnerScopeAst<T>::~InnerScopeAst() = default;

template <typename T>
auto spp::asts::InnerScopeAst<T>::PosStart() const -> std::size_t {
  // Use the "{" token.
  return TokL->PosStart();
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::PosEnd() const -> std::size_t {
  // Use the "}" token.
  return TokR->PosEnd();
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<InnerScopeAst>(
    AstClone(TokL), AstCloneVec(Members), AstClone(TokR));
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW("{").append(not Members.empty() ? "\n" : "");
  SPP_STRING_EXTEND(Members, "\n");
  SPP_STRING_APPEND_RAW(not Members.empty() ? "\n" : "");
  SPP_STRING_APPEND_RAW("}");
  SPP_STRING_END;
}

template <typename T>
auto spp::asts::InnerScopeAst<T>::FinalMember() const -> Ast* {
  return Members.empty() ? TokR->To<Ast>() : Members.back()->template To<Ast>();
}

CLANG_STRICT_TEMPLATE_FULLY_QUALIFIED_INSTANTIATION
template struct spp::asts::InnerScopeAst<spp::Unique<Ast>>;
SPP_MOD_END
