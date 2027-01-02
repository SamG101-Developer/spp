module;
#include <spp/macros.hpp>

export module spp.asts.site;
import spp.lex.tokens;
import spp.utils.types;
import std;

use(spp::asts, struct Ast);
use(spp::asts, struct Site);

/// Somewhere in the source an error can point at: a node, or a token (which is
/// no node of its own). A node is kept as itself, not as where it is, as an
/// error narrows a call to the part it is about, and a join gives its nodes
/// back. A token is a copy, so it outlives what it was written in. Absent as a
/// "Token" is.
SPP_EXP_CLS struct spp::asts::Site {
  Ast const *Node = nullptr;
  lex::Token Tok;

  Site() = default;
  Site(std::nullptr_t);
  Site(Ast const &node);
  Site(lex::Token tok);

  /// A node that may not be there.
  explicit Site(Ast const *node);

  SPP_ATTR_NODISCARD auto PosStart() const -> std::size_t;
  SPP_ATTR_NODISCARD auto PosEnd() const -> std::size_t;
  SPP_ATTR_NODISCARD auto ToString() const -> Str;

  /// Whether both are the same node, or the same token.
  auto operator==(Site const &) const -> bool;
  auto operator==(std::nullptr_t) const -> bool;
};
