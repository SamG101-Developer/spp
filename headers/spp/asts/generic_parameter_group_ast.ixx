module;
#include <spp/macros.hpp>

export module spp.asts.generic_parameter_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.interner;
import spp.utils.types;
import llvm;
import std;

use_common(GenericParameterGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct TokenAst);

SPP_EXP_CLS struct spp::asts::GenericParameterGroupAst final : Ast {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(GenericParameterGroupAst);

  /// The "[" token that opens the generic parameter group.
  Unique<TokenAst> TokL;

  /// The parameters in the group. This can contain both
  /// required and optional parameters.
  Vec<Unique<GenericParameterAst>> Params;

  /// The "]" token that closes the generic parameter group.
  Unique<TokenAst> TokR;

  static auto NewEmpty() -> Unique<GenericParameterGroupAst>;

  static auto NewEmptyShared() -> Shared<GenericParameterGroupAst>;

  GenericParameterGroupAst(
    decltype(TokL) &&tok_l,
    decltype(Params) &&params,
    decltype(TokR) &&tok_r);

  ~GenericParameterGroupAst() override;

  auto Stage2_GenTopLvlScopes(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage4_ResolveDeclarations(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  SPP_ATTR_NODISCARD auto GetOptionalParams() const -> Vec<GenericParameterAst*>;

  SPP_ATTR_NODISCARD auto GetVariadicParam() const -> GenericParameterAst*;

  SPP_ATTR_NODISCARD auto GetCompParams() const -> Vec<GenericParameterAst*>;

  SPP_ATTR_NODISCARD auto GetTypeParams() const -> Vec<GenericParameterAst*>;

  /// The identity ("ParamId") of the parameter named "name" (interned), type or comp; none when no parameter here is
  /// (or it has no identity yet).
  SPP_ATTR_NODISCARD auto ParamIdNamed(utils::InternedId name) const -> Opt<std::uint64_t>;

  SPP_ATTR_NODISCARD auto OptionalToRequired() const -> Unique<GenericParameterGroupAst>;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::GenericParameterGroupAst)
