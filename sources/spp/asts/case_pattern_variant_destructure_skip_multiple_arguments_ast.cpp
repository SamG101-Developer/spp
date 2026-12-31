module;
#include <spp/macros.hpp>

module spp.asts.case_pattern_variant_destructure_skip_multiple_arguments_ast;
import spp.asts.ast;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_single_identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.local_variable_destructure_skip_multiple_arguments_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;
import spp.utils.ptr;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::CasePatternVariantDestructureSkipMultipleArgumentsAst(
  const lex::Token tok_ellipsis,
  Unique<CasePatternVariantAst> &&binding) :
  TokEllipsis(tok_ellipsis.Or(lex::SppTokenType::TK_DOUBLE_DOT)),
  Binding(unique_cast<CasePatternVariantSingleIdentifierAst>(std::move(binding))) {
}

spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::~CasePatternVariantDestructureSkipMultipleArgumentsAst()
= default;

auto spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::PosStart() const -> std::size_t {
  // Use the ".." token.
  return TokEllipsis.PosStart();
}

auto spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::PosEnd() const -> std::size_t {
  // Use the binding or the ".." token.
  return Binding ? Binding->PosEnd() : TokEllipsis.PosEnd();
}

auto spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<CasePatternVariantDestructureSkipMultipleArgumentsAst>(
    TokEllipsis,
    AstClone(Binding));
}

auto spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(TokEllipsis.Text());
  SPP_STRING_APPEND(Binding);
  SPP_STRING_END;
}

auto spp::asts::CasePatternVariantDestructureSkipMultipleArgumentsAst::ConvToVar(
  CompilerMetaData &meta) -> Unique<LocalVariableAst> {
  // Create the local variable destructure attribute binding AST.
  auto var = MakeUnique<LocalVariableDestructureSkipMultipleArgumentsAst>(
    TokEllipsis, Binding ? Binding->ConvToVar(meta) : nullptr);
  var->MarkFromCasePattern();
  return var;
}

SPP_MOD_END
