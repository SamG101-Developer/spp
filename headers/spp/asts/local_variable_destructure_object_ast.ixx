module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_destructure_object_ast;
import spp.asts.ast_kind;
import spp.asts.local_variable_ast;
import spp.asts.local_variable_destructure_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableDestructureObjectAst);
use(spp::asts, struct CasePatternVariantDestructureObjectAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// An object destructure: "let Point(x, y) = p". From a "case" pattern,
/// it may also narrow a variant value to the member it names.
SPP_EXP_CLS struct spp::asts::LocalVariableDestructureObjectAst final : LocalVariableDestructureAst {
  SPP_AST_KEY_FUNCTIONS(LocalVariableDestructureObjectAst);

  /// The type of the object being destructured, used to
  /// infer the types of the destructured elements from the
  /// attribute types.
  Shared<TypeAst> Type;

  LocalVariableDestructureObjectAst(
    decltype(Type) &&type,
    decltype(TokL) &&tok_l,
    decltype(Elems) &&elems,
    decltype(TokR) &&tok_r);

  ~LocalVariableDestructureObjectAst() override;

  auto Stage7_AnalyseSemantics(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;
};
