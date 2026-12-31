module;
#include <spp/macros.hpp>

module spp.asts.convention_ref_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ConventionRefAst::ConventionRefAst(
  const lex::Token tok_borrow) :
  ConventionAst(ConventionTag::REF),
  TokBorrow(tok_borrow.Or(lex::SppTokenType::TK_BORROW)) {
}

spp::asts::ConventionRefAst::~ConventionRefAst() = default;

auto spp::asts::ConventionRefAst::PosStart() const -> std::size_t {
  // Use the "&" token.
  return TokBorrow.PosStart();
}

auto spp::asts::ConventionRefAst::PosEnd() const -> std::size_t {
  // Use the "&" token.
  return TokBorrow.PosEnd();
}

auto spp::asts::ConventionRefAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ConventionRefAst>(
    TokBorrow);
}

auto spp::asts::ConventionRefAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(TokBorrow.Text());
  SPP_STRING_END;
}

SPP_MOD_END
