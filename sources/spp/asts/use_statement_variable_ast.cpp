module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.use_statement_variable_ast;
import spp.analyse.scopes.scope_manager;
import spp.asts.annotation_ast;
import spp.asts.cmp_statement_ast;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.token_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::UseStatementVariableAst::UseStatementVariableAst(
  decltype(Annotations) &&annotations,
  decltype(TokUse) &&tok_use,
  decltype(OldVar) old_var) :
  Annotations(std::move(annotations)),
  TokUse(std::move(tok_use)),
  OldVar(std::move(old_var)),
  _Conversion(nullptr) {
}

spp::asts::UseStatementVariableAst::~UseStatementVariableAst() = default;

auto spp::asts::UseStatementVariableAst::PosStart() const -> std::size_t {
  // Use the "use" token.
  return TokUse->PosStart();
}

auto spp::asts::UseStatementVariableAst::PosEnd() const -> std::size_t {
  // Use the old variable.
  return OldVar->PosEnd();
}

auto spp::asts::UseStatementVariableAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<UseStatementVariableAst>(
    AstCloneVec(Annotations),
    AstClone(TokUse),
    AstClone(OldVar));
  ast->_Ctx = _Ctx;
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::UseStatementVariableAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(TokUse).append(" ");
  SPP_STRING_APPEND(OldVar);
  SPP_STRING_END;
}

auto spp::asts::UseStatementVariableAst::HeldAnnotations() -> Vec<Unique<AnnotationAst>>& {
  return _Conversion != nullptr ? _Conversion->Annotations : Annotations;
}

auto spp::asts::UseStatementVariableAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Pre-process the annotations.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->SetAstCtx(*this); }
}

auto spp::asts::UseStatementVariableAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create the conversion.
  auto identifier = AstCloneShared(OldVar->ExprParts().back());
  _Conversion = MakeUnique<CmpStatementAst>(
    std::move(Annotations), nullptr, std::move(identifier), nullptr, nullptr, nullptr, AstClone(OldVar));
  _Conversion->MarkFromUseStatement();
  _Conversion->Stage2_GenTopLvlScopes(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Analyse semantics for the conversion AST.
  _Conversion->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check memory for the conversion AST.
  _Conversion->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::UseStatementVariableAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Code gen for the conversion AST.
  return _Conversion->Stage10_PreCodeGen(sm, meta, ctx);
}

SPP_MOD_END
