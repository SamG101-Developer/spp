module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_destructure_array_ast;
import spp.asts.ast_kind;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableDestructureArrayAst);
use(spp::asts, struct CasePatternVariantDestructureArrayAst);
use(spp::asts, struct TokenAst);

/// An array destructure: "let [a, b] = xs".
SPP_EXP_CLS struct spp::asts::LocalVariableDestructureArrayAst final : LocalVariableDestructureAst {
  SPP_AST_KEY_FUNCTIONS(LocalVariableDestructureArrayAst);

  LocalVariableDestructureArrayAst(
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elems,
    decltype(TokR) &&tok_r);

  ~LocalVariableDestructureArrayAst() override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;
};
