module;
#include <spp/macros.hpp>

module spp.asts.site;
import spp.asts.ast;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, Ast);

SPP_MOD_BEGIN
spp::asts::Site::Site(std::nullptr_t) {
}

spp::asts::Site::Site(Ast const &node) :
  Node(&node) {
}

spp::asts::Site::Site(const lex::Token tok) :
  Tok(tok) {
}

spp::asts::Site::Site(Ast const *const node) :
  Node(node) {
}

auto spp::asts::Site::PosStart() const -> std::size_t {
  return Node != nullptr ? Node->PosStart() : Tok.PosStart();
}

auto spp::asts::Site::PosEnd() const -> std::size_t {
  return Node != nullptr ? Node->PosEnd() : Tok.PosEnd();
}

auto spp::asts::Site::ToString() const -> Str {
  return Node != nullptr ? Node->ToString() : Str(Tok.Text());
}

auto spp::asts::Site::operator==(Site const &other) const -> bool {
  return Node == other.Node and Tok.Kind() == other.Tok.Kind() and Tok.PosStart() == other.Tok.PosStart();
}

auto spp::asts::Site::operator==(std::nullptr_t) const -> bool {
  return Node == nullptr and Tok == nullptr;
}
SPP_MOD_END
