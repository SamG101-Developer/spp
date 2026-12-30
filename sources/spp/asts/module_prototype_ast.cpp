module;
#include <spp/macros.hpp>

module spp.asts.module_prototype_ast;
import spp.asts.identifier_ast;
import spp.asts.module_implementation_ast;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.utils.files;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);
use_alias(spp::compiler, CompilerBoot);

SPP_MOD_BEGIN
spp::asts::ModulePrototypeAst::ModulePrototypeAst(
  decltype(Impl) &&impl) :
  Impl(std::move(impl)) {
}

spp::asts::ModulePrototypeAst::~ModulePrototypeAst() = default;

auto spp::asts::ModulePrototypeAst::PosStart() const -> std::size_t {
  // Use the impl.
  return Impl->PosStart();
}

auto spp::asts::ModulePrototypeAst::PosEnd() const -> std::size_t {
  // Use the impl.
  return Impl->PosEnd();
}

auto spp::asts::ModulePrototypeAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ModulePrototypeAst>(
    AstClone(Impl));
}

auto spp::asts::ModulePrototypeAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(Impl);
  SPP_STRING_END;
}

auto spp::asts::ModulePrototypeAst::PreProcess(
  Opt<Ast&> ctx) -> void {
  // Shift to implementation.
  Ast::PreProcess(ctx);
  Impl->PreProcess(*this);
}

auto spp::asts::ModulePrototypeAst::DeclareNames(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to implementation.
  Impl->DeclareNames(sm, meta);
}

auto spp::asts::ModulePrototypeAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to implementation.
  Impl->Analyse(sm, meta);
}

auto spp::asts::ModulePrototypeAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to implementation.
  Impl->CheckMemory(sm, meta);
}

auto spp::asts::ModulePrototypeAst::PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to implementation.
  return Impl->PreCodeGen(sm, meta, ctx);
}

auto spp::asts::ModulePrototypeAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to implementation.
  return Impl->CodeGen(sm, meta, ctx);
}

SPP_MOD_END
