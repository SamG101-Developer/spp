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
use(spp::asts, struct TokenAst);

/// An optional parameter in a function prototype, which has a
/// default value and can be omitted when calling the function.
SPP_EXP_CLS struct spp::asts::FunctionParameterOptionalAst final : FunctionParameterAst {
  SPP_AST_KEY_FUNCTIONS(FunctionParameterOptionalAst);

  /// The "=" token separating the parameter from its default.
  Unique<TokenAst> TokAssign;

  /// The default value, used if the argument is not provided. Stays
  /// as written: each call leaving it out analyses a copy.
  Unique<ExpressionAst> DefaultVal;

  FunctionParameterOptionalAst(
    decltype(Var) &&var,
    decltype(TokColon) &&tok_colon,
    Shared<TypeAst> type,
    decltype(TokAssign) &&tok_assign,
    decltype(DefaultVal) &&default_val);

  ~FunctionParameterOptionalAst() override;

  /// Analyse the default value, and check it against the type. Run
  /// once: for a declared function once every signature is known
  /// ("FunctionPrototypeAst::AnalysePendingDefaults"), for an
  /// instance as its own signature is analysed.
  auto AnalyseDefault(ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

private:
  /// "DefaultVal", checked where it is declared.
  analyse::utils::default_values::DeclaredDefault _Default;
};
