module;
#include <spp/macros.hpp>

export module spp.asts.module_implementation_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ModuleImplementationAst);

/// The implementation of a module, containing the module
/// members that define its functionality and structure.
SPP_EXP_CLS struct spp::asts::ModuleImplementationAst final : Ast {
  SPP_AST_KEY_FUNCTIONS_NEVER_CLONED(ModuleImplementationAst);

  /// The module members in the implementation: function and
  /// class implementations, and other module-level constructs.
  Vec<Unique<Ast>> Members;

  explicit ModuleImplementationAst(
    decltype(Members) &&members);

  ~ModuleImplementationAst() override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto CodeGen(ScopeManager &, CompilerMetaData &, codegen::LlvmCtx &) -> llvm::Value* override;
};
