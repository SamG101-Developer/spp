module;
#include <spp/macros.hpp>

export module spp.asts.function_call_argument_ast;
import spp.asts.ast;
import spp.asts.mixins.orderable_ast;
import spp.asts.mixins.type_inferrable_ast;
import spp.asts.utils.orderable;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(FunctionCallArgumentAst);
use(spp::asts, struct ConventionAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct PostfixExpressionOperatorFunctionCallAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// The base class for an argument in a function call, inherited
/// into the "positional" and "keyword" variants.
SPP_EXP_CLS struct spp::asts::FunctionCallArgumentAst : Ast, mixins::OrderableAst, mixins::TypeInferrableAst {
  using Ast::Ast;

  /// The convention on the argument being passed into the
  /// function call. Applies to positional and keyword arguments.
  Unique<ConventionAst> Conv;

  /// The expression being passed as the argument. Both
  /// positional and keyword arguments have a value.
  Unique<ExpressionAst> Val;

  /// A temporary borrowed here ("f(&mk())"): nothing holds it past
  /// the call, so its statement drops it at its end. Set by memory
  /// checking ("borrows").
  mutable bool DropsTemporary = false;

  FunctionCallArgumentAst(
    decltype(Conv) &&conv,
    decltype(Val) &&val,
    utils::OrderableTag order_tag);

  ~FunctionCallArgumentAst() override;

  /// Whether the argument spreads a tuple or a pack ("..t"). The
  /// group expands every closed one into its elements, so one left
  /// after its analysis spreads an open tuple (a template's variadic
  /// parameter, of unknown length).
  SPP_ATTR_NODISCARD auto IsSpread() const -> bool;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto InferType(
    ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto IsAllowedInDefault() const -> bool override;
};
