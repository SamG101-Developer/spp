module;
#include <spp/macros.hpp>

export module spp.asts.function_parameter_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(FunctionParameterGroupAst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct FunctionParameterAst);
use(spp::asts, struct FunctionParameterOptionalAst);
use(spp::asts, struct FunctionParameterRequiredAst);
use(spp::asts, struct FunctionParameterSelfAst);
use(spp::asts, struct FunctionParameterVariadicAst);
use(spp::asts, struct TokenAst);

/// A group of function parameters in a function prototype.
SPP_EXP_CLS struct spp::asts::FunctionParameterGroupAst final : Ast {
  SPP_AST_KEY_FUNCTIONS(FunctionParameterGroupAst);

  /// The "(" token that opens the parameter group.
  Unique<TokenAst> TokL;

  /// The parameters in the group. This can contain self,
  /// required, optional and variadic parameters.
  Vec<Unique<FunctionParameterAst>> Params;

  /// The ")" token that closes the parameter group.
  Unique<TokenAst> TokR;

  FunctionParameterGroupAst(
    decltype(TokL) &&tok_l,
    decltype(Params) &&params,
    decltype(TokR) &&tok_r);

  ~FunctionParameterGroupAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  /// Bind each parameter's storage to its incoming argument, in declaration order, from llvm argument "first_arg"
  /// (a closure's 1: its env is 0). "Stage11_CodeGen" binds from 0.
  auto CodeGenParams(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx, unsigned first_arg) -> void;

  SPP_ATTR_NODISCARD auto GetAllParams() const -> Vec<FunctionParameterAst*>;

  SPP_ATTR_NODISCARD auto GetSelfParam() const -> FunctionParameterSelfAst*;

  SPP_ATTR_NODISCARD auto GetOptionalParams() const -> Vec<FunctionParameterOptionalAst*>;

  SPP_ATTR_NODISCARD auto GetVariadicParam() const -> FunctionParameterVariadicAst*;

  SPP_ATTR_NODISCARD auto GetNonSelfParams() const -> Vec<FunctionParameterAst*>;

  /// Whether "param"'s type is "Void" read in "scope": a value of
  /// type "Void" is no value, so a parameter of it is no parameter.
  SPP_ATTR_NODISCARD static auto IsVoidParam(FunctionParameterAst const &param, Scope const &scope) -> bool;

  /// Remove the parameters whose type is "Void" in "scope". Done by
  /// the prototype that owns this group, once its parameter types
  /// are known. They are kept apart, as is the declared order
  /// ("GetDeclaredParams").
  auto RemoveVoidParams(Scope const &scope) -> void;

  /// The parameters as declared, a by-value "Void" one included. "RemoveVoidParams" takes those out of "Params",
  /// which moves every parameter after one; an intrinsic reads its parameters by position, so reads them here, where
  /// a stripped one is still in its place (its value is "{}", "fn_impls::MemOpsValue").
  SPP_ATTR_NODISCARD auto GetDeclaredParams() const -> Vec<FunctionParameterAst*>;

  /// "GetDeclaredParams" without "self".
  SPP_ATTR_NODISCARD auto GetDeclaredNonSelfParams() const -> Vec<FunctionParameterAst*>;

private:
  /// The parameters "RemoveVoidParams" took out, and every parameter in the
  /// order declared, once it has run (empty before).
  Vec<Unique<FunctionParameterAst>> _VoidParams;
  Vec<FunctionParameterAst*> _Declared;
};
