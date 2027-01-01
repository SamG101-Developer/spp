module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.held_value_ast;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.mem_utils;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_coerce;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, MetaGuard);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::HeldValueAst::HeldValueAst(
  decltype(Value) &&value,
  decltype(Type) type) :
  Value(std::move(value)),
  Type(std::move(type)) {
}

spp::asts::HeldValueAst::~HeldValueAst() = default;

auto spp::asts::HeldValueAst::PosStart() const -> std::size_t {
  // Use the value.
  return Value->PosStart();
}

auto spp::asts::HeldValueAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Value->PosEnd();
}

auto spp::asts::HeldValueAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<HeldValueAst>(
    AstClone(Value),
    AstCloneShared(Type));
}

auto spp::asts::HeldValueAst::ToString() const -> Str {
  return Value->ToString();
}

auto spp::asts::HeldValueAst::Bare() const -> ExpressionAst& {
  auto const &value = *Unparenthesised(*Value);
  auto const *const held = value.To<HeldValueAst>();
  return held != nullptr ? held->Bare() : const_cast<ExpressionAst&>(*value.As<ExpressionAst>());
}

auto spp::asts::HeldValueAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // The value goes into the type, so "[None, Some(val=1)]" is
  // an array of what the type's elements are.
  const auto _meta_guard = MetaGuard(meta);
  meta.ClearAssignmentTarget();
  meta.AssignmentTargetType = Type;
  Value->Analyse(sm, meta);
}

auto spp::asts::HeldValueAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using namespace spp::analyse::utils;
  Value->CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(*Value, *this, sm, meta, {.MarkMoves = false});
}

auto spp::asts::HeldValueAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate the value, and put it into the type.
  auto *const value = Value->CodeGen(sm, meta, ctx);
  return codegen::CoerceToSlot(value, InferTypeRef(sm, meta), Value->InferTypeRef(sm, meta), sm, "held", ctx);
}

auto spp::asts::HeldValueAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // A result is a value alone: what holds it has its type.
  Value->QueryCompTime(sm, meta);
}

auto spp::asts::HeldValueAst::InferType(
  ScopeManager &, CompilerMetaData &) -> Shared<TypeAst> {
  return Type;
}

auto spp::asts::HeldValueAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &) -> TypeRef {
  return TypeRef::Of(*Type, *sm.CurrentScope);
}

SPP_MOD_END
