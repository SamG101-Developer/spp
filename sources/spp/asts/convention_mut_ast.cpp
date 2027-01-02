module;
#include <spp/macros.hpp>

module spp.asts.convention_mut_ast;
import spp.asts.ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ConventionMutAst::ConventionMutAst(
  const lex::Token tok_borrow,
  const lex::Token tok_mut) :
  ConventionAst(ConventionTag::MUT),
  TokBorrow(tok_borrow.Or(lex::SppTokenType::TK_BORROW)),
  TokMut(tok_mut.Or(lex::SppTokenType::KW_MUT)) {
}

spp::asts::ConventionMutAst::~ConventionMutAst() = default;

auto spp::asts::ConventionMutAst::PosStart() const -> std::size_t {
  // Use the "&" token.
  return TokBorrow.PosStart();
}

auto spp::asts::ConventionMutAst::PosEnd() const -> std::size_t {
  // Use the "mut" token.
  return TokMut.PosEnd();
}

auto spp::asts::ConventionMutAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ConventionMutAst>(
    TokBorrow,
    TokMut);
}

auto spp::asts::ConventionMutAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(TokBorrow.Text());
  SPP_STRING_APPEND_RAW(TokMut.Text()).append(" ");
  SPP_STRING_END;
}

SPP_MOD_END
