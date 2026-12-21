module;
#include <spp/macros.hpp>

export module spp.asts.ret_statement_ast;
import spp.analyse.utils.drop_utils;
import spp.asts.ast_kind;
import spp.asts.statement_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(RetStatementAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

SPP_EXP_CLS struct spp::asts::RetStatementAst final : StatementAst {
  SPP_AST_KEY_FUNCTIONS(RetStatementAst);

  /// The "ret" token that starts this statement.
  Unique<TokenAst> TokRet;

  /// The optional value being returned from the function.
  Unique<ExpressionAst> Expr;

  struct {
    Shared<TypeAst> _OriginalRetType;
  } Source;

  RetStatementAst(
    decltype(TokRet) &&tok_ret,
    decltype(Expr) &&val);

  ~RetStatementAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Emit a return of "expr" (none for a bare "ret") from the
  /// function being generated, coerced to "ret_type" (else the
  /// enclosing function's), after what the scopes it leaves
  /// deferred. "site" is where an error is reported. Shared by
  /// "ret" and by a "gen" in a lowered "GenOnce", which reads as
  /// a return; "expr" is only read, so either can be generated
  /// again. Each scope left drops what "owned" lists for it.
  static auto EmitReturn(
    Opt<ExpressionAst&> expr, Shared<TypeAst> const &ret_type, Ast const &site, ScopeManager &sm,
    CompilerMetaData &meta, codegen::LlvmCtx &ctx,
    analyse::utils::drop_utils::OwnedScopes const &owned = {}) -> llvm::Value*;

  SPP_ATTR_NODISCARD auto Diverges(ScopeManager &sm, CompilerMetaData &meta) -> bool override;

private:
  Shared<TypeAst> _RetType;

  /// What each scope the "ret" leaves still owns there, innermost
  /// first ("drop_utils::OwnedUpToFn").
  analyse::utils::drop_utils::OwnedScopes _OwnedAtExit;
};
