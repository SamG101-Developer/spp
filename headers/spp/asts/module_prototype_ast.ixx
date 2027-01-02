module;
#include <spp/macros.hpp>

export module spp.asts.module_prototype_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ModulePrototypeAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct ModuleImplementationAst);
use(spp::compiler, struct CompilerBoot);

/// A prototype for a module, containing the implementation of
/// the module.
SPP_EXP_CLS struct spp::asts::ModulePrototypeAst final : Ast {
  /// The file path of the module prototype, used by the compiler to resolve
  /// module imports. Not got from parsing children asts.
  Path FilePath = "";

  /// Who shipped this module - the dependency's name, or nothing for the
  /// project's own.
  Opt<Str> Owner;

  /// The module implementation ast this prototype represents.
  Unique<ModuleImplementationAst> Impl;

  explicit ModulePrototypeAst(
    decltype(Impl) &&impl);

  ~ModulePrototypeAst() override;

  SPP_AST_KEY_FUNCTIONS_NEVER_CLONED(ModulePrototypeAst);

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;
};
