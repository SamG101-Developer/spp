module;
#include <spp/macros.hpp>

export module spp.asts.coroutine_prototype_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.function_prototype_ast;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_fn;
import spp.utils.types;
import llvm;
import std;

use_common(CoroutinePrototypeAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::CoroutinePrototypeAst final : FunctionPrototypeAst {
  SPP_AST_KIND(CoroutinePrototypeAst)

  CoroutinePrototypeAst(
    decltype(Annotations) &&annotations,
    decltype(TokCmp) &&tok_cmp,
    decltype(TokFun) &&tok_fun,
    decltype(Name) name,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(FnParamGroup) &&param_group,
    decltype(TokArrow) &&tok_arrow,
    decltype(ReturnType) return_type,
    decltype(Impl) &&impl);

  ~CoroutinePrototypeAst() override;

  SPP_ATTR_NODISCARD auto Clone() const -> Unique<Ast> override;

  SPP_ATTR_NODISCARD auto CloneSignature() const -> Unique<FunctionPrototypeAst> override;

  auto IsCoroutine() const -> bool override;

  SPP_ATTR_NODISCARD auto OnceYieldType() const -> Shared<TypeAst> override;

protected:
  auto Stage8_AfterParams(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto _BeforeBody(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto _AfterBody(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto _EmitPrologue(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void override;

  auto _EmitBody(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void override;

  auto _EmitEpilogue(
    llvm::BasicBlock &entry_bb, ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> void override;

private:
  bool _IsOnce;
  Shared<TypeAst> _YieldType;
  Shared<TypeRef> _SendRef;

  /// What the frame owns at the initial suspend, before the body has run: the
  /// parameters taken by value, as "OwnedAtSuspend" records them. Dropped if
  /// the coroutine is destroyed without ever being resumed.
  analyse::utils::drop_utils::OwnedScopes _OwnedAtStart;

  SPP_ATTR_NODISCARD auto _CloneWithImpl(
    decltype(Impl) &&impl) const -> Unique<CoroutinePrototypeAst>;
};
