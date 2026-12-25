module;
#include <spp/macros.hpp>

export module spp.asts.case_pattern_variant_destructure_object_ast;
import spp.analyse.utils.destructure_utils;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CasePatternVariantDestructureObjectAst);
use(spp::asts, struct LocalVariableAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct VariableSymbol);

/// An object pattern: "case p of { is Point(x, y=0) { .. } }". On a variant
/// subject named by an identifier, it narrows the subject to the member it
/// names for the branch.
SPP_EXP_CLS struct spp::asts::CasePatternVariantDestructureObjectAst final : CasePatternVariantDestructureAst {
  SPP_AST_KEY_FUNCTIONS(CasePatternVariantDestructureObjectAst);

  /// The type of the object being destructured, used to
  /// determine the type of the destructured elements (by
  /// attribute type inference).
  Shared<TypeAst> Type;

  CasePatternVariantDestructureObjectAst(
    decltype(Type) type,
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elems,
    decltype(TokR) &&tok_r);

  ~CasePatternVariantDestructureObjectAst() override;

  static auto FromType(Shared<TypeAst> const &type) -> Unique<CasePatternVariantDestructureObjectAst>;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto EvaluateCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto ConvToVar(CompilerMetaData &meta) -> Unique<LocalVariableAst> override;

private:
  /// The subject and it narrowed, when it is a variable of a variant
  /// type.
  analyse::utils::destructure_utils::NarrowedSubject _Flow;

  /// Put the narrowed subject under its name in the current scope.
  /// Adds the "Some" version of the "Opt" symbol.
  auto _DeclareFlowSymbol(ScopeManager &sm) const -> void;

  /// The subject's symbol as the scope it was declared in holds it now:
  /// a second binding of the same name in that scope supersedes the one
  /// captured at analysis.
  SPP_ATTR_NODISCARD auto _LiveCondSymbol() const -> VariableSymbol const*;
};
