module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_destructure_array_ast;
import spp.asts.ast_kind;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableDestructureArrayAst);
use(spp::asts, struct CasePatternVariantDestructureArrayAst);

/// An array destructure: "let [a, b] = xs".
SPP_EXP_CLS struct spp::asts::LocalVariableDestructureArrayAst final : LocalVariableDestructureAst {
  SPP_AST_KEY_FUNCTIONS(LocalVariableDestructureArrayAst);

  LocalVariableDestructureArrayAst(
    lex::Token tok_l,
    decltype(Elems) &&elems,
    lex::Token tok_r);

  ~LocalVariableDestructureArrayAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
