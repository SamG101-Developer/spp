module;
#include <spp/macros.hpp>

export module spp.asts.case_expression_ast;
import spp.asts.ast_kind;
import spp.asts.primary_expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CaseExpressionAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::body_facts, struct ResolvedCase);
use(spp::asts, struct CaseExpressionBranchAst);
use(spp::asts, struct InnerScopeExpressionAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// Represents conditional branching, either if-like or
/// switch-like. If the "of" keyword follows the condition,
/// pattern matching is used, by combining the condition with
/// the partial fragments that are the branches.
SPP_EXP_CLS struct spp::asts::CaseExpressionAst final : PrimaryExpressionAst {
  SPP_AST_KEY_FUNCTIONS(CaseExpressionAst);

  /// The "case" keyword token.
  Unique<TokenAst> TokCase;

  /// The expression being matched against the branches. For
  /// pattern matching it may not be boolean (but combined
  /// with the partial fragments it will be). Otherwise, the
  /// expression itself must be boolean. As written: analysis
  /// works on a copy ("ResolvedCase::Subject").
  Unique<ExpressionAst> Cond;

  /// The optional "of" keyword, indicating pattern matching
  /// against partial fragments.
  Unique<TokenAst> TokOf;

  /// The branches of the case expression. Symbols can be
  /// created inside the "case" expression scope, available to
  /// all branches, if need be.
  Vec<Unique<CaseExpressionBranchAst>> Branches;

  /// Set when nothing takes this "case"'s value (a statement, a
  /// loop body's final one: "expr_utils::MarkValueDiscarded"). Its
  /// branches need not agree on a type: each one's value is
  /// discarded, and dropped as that ("expr_utils::DiscardValue").
  bool ValueDiscarded = false;

  CaseExpressionAst(
    decltype(TokCase) &&tok_case,
    decltype(Cond) &&cond,
    decltype(TokOf) &&tok_of,
    decltype(Branches) &&branches);

  ~CaseExpressionAst() override;

  static auto NewNonPatternMatch(
    decltype(TokCase) &&tok_case,
    decltype(Cond) &&cond,
    Unique<InnerScopeExpressionAst> &&first,
    decltype(Branches) &&branches)
    -> Unique<CaseExpressionAst>;

  /// Whether this is what an "is" ("x is T(..)") is lowered to: its two
  /// branches yield "true" and "false".
  SPP_ATTR_NODISCARD auto IsFromIsExpr(CompilerMetaData const &meta) const -> bool;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// A "case" diverges when nothing falls through it and every
  /// branch that can match diverges. Its type alone misses one in
  /// statement position, which is never typed "!".
  SPP_ATTR_NODISCARD auto Diverges(
    ScopeManager &sm, CompilerMetaData &meta) -> bool override;

private:
  /// Make the subject the branches match ("ResolvedCase::Subject"), hoisted
  /// into a "let" if a pattern needs it.
  auto _HoistSubject(
    ResolvedCase &resolved, ScopeManager &sm, CompilerMetaData &meta) const -> void;
};
