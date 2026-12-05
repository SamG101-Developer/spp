module;
#include <spp/macros.hpp>

export module spp.asts.case_pattern_variant_destructure_ast;
import spp.asts.case_pattern_variant_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CasePatternVariantDestructureAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct LetStatementInitializedAst);
use(spp::asts, struct LocalVariableAst);
use(spp::asts, struct TokenAst);

/// Base class for the destructuring case patterns (tuple, array,
/// object). Each maps to the "let" destructure of the same shape over
/// the case condition ("ConvToVar"), which introduces its bindings;
/// the literals it tests are the "case"'s plan's
/// ("pattern_solver::Solve"), so it always matches once reached.
SPP_EXP_CLS struct spp::asts::CasePatternVariantDestructureAst : CasePatternVariantAst {
  /// The token opening the pattern: "(" or "[".
  Unique<TokenAst> TokL;

  /// The patterns destructured from the subject. Each element can be
  /// a single identifier, a nested destructuring pattern, a skip, or a
  /// literal.
  Vec<Unique<CasePatternVariantAst>> Elems;

  /// The token closing the pattern: ")" or "]".
  Unique<TokenAst> TokR;

  CasePatternVariantDestructureAst(
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elems,
    decltype(TokR) &&tok_r);

  ~CasePatternVariantDestructureAst() override;

  /// A destructure binds if any of its elements does. An empty one,
  /// or one made only of skips, is a shape test and takes nothing.
  SPP_ATTR_NODISCARD auto BindsByMove() const -> bool override;

  /// Map the pattern to a "let" over the case condition.
  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Check the mapped "let".
  auto Stage8_CheckMemory(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Run the mapped "let" over the case condition, introducing the
  /// bindings. It matches ("true").
  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* override;

  /// Resolve the mapped "let". It matches ("true").
  auto EvaluateCompTime(ScopeManager *sm, CompilerMetaData *meta) -> void override;

protected:
  /// The "let" statement the pattern is converted to, introducing
  /// the variables created by the pattern.
  Unique<LetStatementInitializedAst> _MappedLet;

  /// Map the pattern to a "let" over @p cond introducing its bindings,
  /// analysed here. The nested elements are analysed by the "let".
  auto _AnalyseDestructure(
    ExpressionAst const *cond, ScopeManager *sm, CompilerMetaData *meta) -> void;

  /// Copy the mapped "let" onto a clone.
  auto _CloneInto(CasePatternVariantDestructureAst &clone) const -> void;

  /// Text of the pattern: its tokens around its elements.
  SPP_ATTR_NODISCARD auto _PatternString() const -> Str;

  /// The elements as the "let" destructure's elements ("ConvToVar").
  SPP_ATTR_NODISCARD auto _ElemsToVars(CompilerMetaData *meta) const -> Vec<Unique<LocalVariableAst>>;
};
