module;
#include <spp/macros.hpp>

export module spp.asts.loop_else_statement_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.mixins.type_inferrable_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LoopElseStatementAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct StatementAst);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::LoopElseStatementAst final : Ast, mixins::TypeInferrableAst {
  SPP_AST_KEY_FUNCTIONS(LoopElseStatementAst);

  /// The "else" keyword starting the loop's else statement.
  Unique<TokenAst> TokElse;

  /// The body of the else statement, executed when the loop
  /// ends without an "exit": its condition is false, or its
  /// iterable is exhausted, however many iterations it took
  /// first. It is the loop's value then.
  Unique<InnerScopeExpressionAst> Body;

  LoopElseStatementAst(
    decltype(TokElse) &&tok_else,
    decltype(Body) &&body);

  ~LoopElseStatementAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// Whether its body never reaches its end.
  SPP_ATTR_NODISCARD auto Diverges(ScopeManager &sm, CompilerMetaData &meta) -> bool;
};
