module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.operand_ref_ast;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.asts.identifier_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.functions;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::utils::body_facts, BodyFacts);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::OperandRefAst::OperandRefAst(
  decltype(Operand) operand, Scope *analysed_in, Shared<BodyFacts> facts) :
  Operand(std::move(operand)),
  AnalysedIn(analysed_in),
  Facts(std::move(facts)) {
  // The same node as the operand, whichever of them is asked.
  StandFor(*Operand);
}

spp::asts::OperandRefAst::~OperandRefAst() = default;

auto spp::asts::OperandRefAst::Share(Unique<ExpressionAst> &slot) -> void {
  if (slot->To<TypeAst>() != nullptr or slot->Kind() == AstKind::kOperandRefAst) { return; }
  slot = MakeUnique<OperandRefAst>(Shared<ExpressionAst>(std::move(slot)));
}

auto spp::asts::OperandRefAst::Share(Shared<ExpressionAst> &slot) -> void {
  if (slot->To<TypeAst>() != nullptr or slot->Kind() == AstKind::kOperandRefAst) { return; }
  slot = MakeShared<OperandRefAst>(slot);
}

auto spp::asts::OperandRefAst::ShareFrom(
  Shared<ExpressionAst> &slot, Scope &analysed_in, Shared<BodyFacts> facts) -> void {
  if (slot->To<TypeAst>() != nullptr or slot->Kind() == AstKind::kOperandRefAst) { return; }
  slot = MakeShared<OperandRefAst>(slot, &analysed_in, std::move(facts));
}

auto spp::asts::OperandRefAst::_ToQuery(ScopeManager const &sm) const -> ScopeManager {
  return sm.NewManagerAt(AnalysedIn != nullptr ? *AnalysedIn : *sm.CurrentScope);
}

auto spp::asts::OperandRefAst::_FactsIn(CompilerMetaData const &meta) const -> BodyFacts* {
  return Facts != nullptr ? Facts.get() : meta.Facts;
}

auto spp::asts::OperandRefAst::Referred() const -> Ast* {
  return Operand.get();
}

auto spp::asts::OperandRefAst::AnkerlHash() const -> std::size_t {
  return Operand->AnkerlHash();
}

auto spp::asts::OperandRefAst::PosStart() const -> std::size_t {
  return Operand->PosStart();
}

auto spp::asts::OperandRefAst::PosEnd() const -> std::size_t {
  return Operand->PosEnd();
}

auto spp::asts::OperandRefAst::Clone() const -> Unique<Ast> {
  return MakeUnique<OperandRefAst>(Operand, AnalysedIn, Facts);
}

auto spp::asts::OperandRefAst::ToString() const -> Str {
  return Operand->ToString();
}

auto spp::asts::OperandRefAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  Operand->Stage8_CheckMemory(sm, meta);
}

auto spp::asts::OperandRefAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  return Operand->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::asts::OperandRefAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  Operand->QueryCompTime(sm, meta);
}

auto spp::asts::OperandRefAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  auto tm = _ToQuery(sm);
  return Operand->InferType(tm, meta);
}

auto spp::asts::OperandRefAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  auto tm = _ToQuery(sm);
  return Operand->InferTypeRef(tm, meta);
}

auto spp::asts::OperandRefAst::Diverges(
  ScopeManager &sm, CompilerMetaData &meta) -> bool {
  const auto _facts_guard = spp::utils::functions::ScopedAssign(meta.Facts, _FactsIn(meta));
  auto tm = _ToQuery(sm);
  return Operand->Diverges(tm, meta);
}

auto spp::asts::OperandRefAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  return Operand->Equals(other);
}

auto spp::asts::OperandRefAst::ExprParts() const -> Vec<IdentifierAst*> {
  return Operand->ExprParts();
}

auto spp::asts::OperandRefAst::ReadExpr(
  ExprSubst const &sub) const -> Shared<ExpressionAst> {
  return Operand->ReadExpr(sub);
}

SPP_MOD_END
