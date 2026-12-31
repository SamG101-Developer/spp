module;
#include <spp/macros.hpp>

export module spp.asts.function_parameter_optional_ast;
import spp.analyse.utils.default_values;
import spp.asts.ast_kind;
import spp.asts.function_parameter_ast;
import spp.utils.types;
import std;

use_common(FunctionParameterOptionalAst);
use(spp::asts, struct ExpressionAst);

/// An optional parameter in a function prototype, which has a
/// default value and can be omitted when calling the function.
SPP_EXP_CLS struct spp::asts::FunctionParameterOptionalAst final : FunctionParameterAst {
  SPP_AST_KEY_FUNCTIONS(FunctionParameterOptionalAst);

  /// The default value, used if the argument is not provided. Stays
  /// as written: each call leaving it out analyses a copy.
  Unique<ExpressionAst> DefaultVal;

  FunctionParameterOptionalAst(
    decltype(Var) &&var,
    Shared<TypeAst> type,
    decltype(DefaultVal) &&default_val);

  ~FunctionParameterOptionalAst() override;

  /// Analyse the default value, and check it against the type. Run
  /// once, as a part of its function ("FunctionPrototypeAst::
  /// QueryDefaults").
  auto AnalyseDefault(ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

private:
  /// "DefaultVal", checked where it is declared.
  analyse::utils::default_values::DeclaredDefault _Default;
};
