module;
#include <spp/macros.hpp>

export module spp.asts.case_pattern_variant_destructure_tuple_ast;
import spp.asts.ast_kind;
import spp.asts.case_pattern_variant_ast;
import spp.asts.case_pattern_variant_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(CasePatternVariantDestructureTupleAst);
use(spp::asts, struct LocalVariableAst);

/// A tuple pattern: "case t of { is (a, 0) { .. } }".
SPP_EXP_CLS struct spp::asts::CasePatternVariantDestructureTupleAst final : CasePatternVariantDestructureAst {
  SPP_AST_KEY_FUNCTIONS(CasePatternVariantDestructureTupleAst);

  CasePatternVariantDestructureTupleAst(
    lex::Token tok_l,
    decltype(Elems) &&elems,
    lex::Token tok_r);

  ~CasePatternVariantDestructureTupleAst() override;

  auto ConvToVar(CompilerMetaData &meta) -> Unique<LocalVariableAst> override;
};
