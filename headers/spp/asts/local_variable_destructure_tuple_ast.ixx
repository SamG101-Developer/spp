module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_destructure_tuple_ast;
import spp.asts.ast_kind;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableDestructureTupleAst);
use(spp::asts, struct CasePatternVariantDestructureTupleAst);

/// A tuple destructure: "let (a, b) = t".
SPP_EXP_CLS struct spp::asts::LocalVariableDestructureTupleAst final : LocalVariableDestructureAst {
  SPP_AST_KEY_FUNCTIONS(LocalVariableDestructureTupleAst);

  LocalVariableDestructureTupleAst(
    lex::Token tok_l,
    decltype(Elems) &&elems,
    lex::Token tok_r);

  ~LocalVariableDestructureTupleAst() override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;
};
