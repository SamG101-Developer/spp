module;
#include <spp/macros.hpp>

export module spp.asts.literal_ast;
import spp.asts.primary_expression_ast;
import spp.lex.tokens;
import spp.utils.types;
import std;

use_common(LiteralAst);
use(spp::asts, struct LiteralText);

GCC_BUGZILLA_127346_FORWARD_DECL_GLOBAL_FRAGMENT
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct ArrayLiteralRepeatedElementAst);
use(spp::asts, struct ArrayLiteralExplicitElementsAst);
use(spp::asts, struct BooleanLiteralAst);
use(spp::asts, struct CharLiteralAst);
use(spp::asts, struct FloatLiteralAst);
use(spp::asts, struct IntegerLiteralAst);
use(spp::asts, struct StringLiteralAst);
use(spp::asts, struct TupleLiteralAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

/// The text of a literal and where it is. Owned, unlike a "Lexeme", as the
/// compiler makes literals too (an array's size, a folded value).
SPP_EXP_CLS struct spp::asts::LiteralText {
  std::size_t Pos;
  Str Text;

  LiteralText(const std::size_t pos, Str text) :
    Pos(pos), Text(std::move(text)) {
  }

  LiteralText(const lex::Lexeme lexeme) :
    Pos(lexeme.Pos), Text(lexeme.Text) {
  }

  SPP_ATTR_NODISCARD auto PosStart() const -> std::size_t { return Pos; }

  SPP_ATTR_NODISCARD auto PosEnd() const -> std::size_t { return Pos + Text.length(); }
};

SPP_EXP_CLS struct spp::asts::LiteralAst : PrimaryExpressionAst {
  LiteralAst();
  ~LiteralAst() override;

  /// A literal is its own comp-time value: a copy of it. One made of elements ("ElementsLiteralAst") evaluates them.
  auto QueryCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
