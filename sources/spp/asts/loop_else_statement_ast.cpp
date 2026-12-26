module;
#include <spp/macros.hpp>

module spp.asts.loop_else_statement_ast;
import spp.analyse.scopes.scope_block_name;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.identifier_ast;
import spp.asts.inner_scope_expression_ast;
import spp.asts.statement_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeBlockName);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::LoopElseStatementAst::LoopElseStatementAst(
  decltype(TokElse) &&tok_else,
  decltype(Body) &&body) :
  TokElse(std::move(tok_else)),
  Body(std::move(body)) {
}

spp::asts::LoopElseStatementAst::~LoopElseStatementAst() = default;

auto spp::asts::LoopElseStatementAst::PosStart() const -> std::size_t {
  // Use the "else" token.
  return TokElse->PosStart();
}

auto spp::asts::LoopElseStatementAst::PosEnd() const -> std::size_t {
  // Use the "else" token.
  return TokElse->PosEnd();
}

auto spp::asts::LoopElseStatementAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<LoopElseStatementAst>(
    AstClone(TokElse),
    AstClone(Body));
}

auto spp::asts::LoopElseStatementAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokElse);
  SPP_STRING_APPEND(Body);
  SPP_STRING_END;
}

auto spp::asts::LoopElseStatementAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Create a scope and analyse the body.
  auto scope_name = ScopeBlockName::FromParts(
    "loop-else-stmt", {}, PosStart());
  const auto _scope_guard = sm.Open(std::move(scope_name), *this);
  Body->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::LoopElseStatementAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the body for memory issues.
  const auto _scope_guard = sm.Enter(*this);
  Body->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::LoopElseStatementAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate code for the body.
  const auto _scope_guard = sm.Enter(*this);
  return Body->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::LoopElseStatementAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // The type of an else statement is the type of its body.
  auto tm = sm.NewManagerIn(*this);
  return Body->InferType(tm, meta);
}

auto spp::asts::LoopElseStatementAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  auto tm = sm.NewManagerIn(*this);
  return Body->InferTypeRef(tm, meta);
}

auto spp::asts::LoopElseStatementAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  auto tm = sm.NewManagerIn(*this);
  return Body->Diverges(tm, meta);
}

SPP_MOD_END
