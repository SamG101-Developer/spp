module;
#include <spp/macros.hpp>

export module spp.asts.object_initializer_ast;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ObjectInitializerAst);
use(spp::analyse::scopes, struct ExprSubst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct ObjectInitializerArgumentGroupAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::ObjectInitializerAst final : PrimaryExpressionAst {
  SPP_AST_KEY_FUNCTIONS(ObjectInitializerAst);

  /// The type of the object being created.
  Shared<TypeAst> Type;

  /// The argument group, whose arguments are passed into the
  /// attributes of the object being created.
  Unique<ObjectInitializerArgumentGroupAst> ArgGroup;

  /// Whether the author wrote this initializer, rather than the
  /// compiler building it for its own analysis. Needed for the
  /// zero-type initialisation check.
  bool IsWritten = false;

  ObjectInitializerAst(
    decltype(Type) type,
    decltype(ArgGroup) &&arg_group);

  ~ObjectInitializerAst() override;

  /// The type of the value made: "Type" as analysis resolved it, its
  /// unwritten arguments inferred, or as it stands before that.
  SPP_ATTR_NODISCARD auto SettledType() const -> Shared<TypeAst> const&;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  SPP_ATTR_NODISCARD auto ReadExpr(
    ExprSubst const &sub) const -> Shared<ExpressionAst> override;

};
