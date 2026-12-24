module;
#include <spp/macros.hpp>

export module spp.asts.generic_argument_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.comp_value;
import spp.asts.utils.orderable;
import spp.utils.types;
import std;

use_common(GenericArgumentAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);

/// A generic argument: a type, passed like "std::Vec[Str]", or
/// a compile time value, passed like "std::Arr[Str, 100_uz]".
/// Either is given by keyword ("T=Str") or by position. Exactly
/// one of "TypeVal" and "CompVal" is set.
SPP_EXP_CLS struct spp::asts::GenericArgumentAst final :
  Ast, mixins::OrderableAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(GenericArgumentAst);

  /// The "=" token separating a keyword argument's name from
  /// its value. Null for a positional one.
  Unique<TokenAst> TokAssign;

  /// The value of a type argument. Null for a comp argument.
  Shared<TypeAst> TypeVal;

  /// The value of a comp argument. Any type is allowed, as any
  /// type can be represented at compile time. Null for a type
  /// argument.
  utils::CompValue CompVal;

  /// The type of the comp parameter this argument binds, when it is known before analysis and has a type of its own
  /// ("comp_generics::ExpectCompParamTypes", "OverloadSolver::ExpectedCompArgTypes"): the value's target, as a "let"
  /// type is its value's, so "[Some(val=1), None]" is an "[Opt[U64]; 2_uz]". Null otherwise.
  Shared<TypeRef> ExpectedCompType;

  /// Analyse the comp value itself, and hold it as analysed
  /// ("OperandRefAst"): naming an argument analyses it, and so does
  /// each analysis of the type it is written in. A literal or a name
  /// is left as it is.
  auto AnalyseCompValInPlace(ScopeManager &sm, CompilerMetaData &meta) -> void;

  static auto NewType(
    Shared<TypeAst> name, decltype(TypeVal) val) -> Unique<GenericArgumentAst>;

  static auto NewComp(
    Shared<TypeAst> name, Shared<ExpressionAst> val) -> Unique<GenericArgumentAst>;

  GenericArgumentAst(
    Shared<TypeAst> name,
    decltype(TokAssign) &&tok_assign,
    decltype(TypeVal) type_val,
    Shared<ExpressionAst> comp_val);

  ~GenericArgumentAst() override;

  auto operator==(GenericArgumentAst const &other) const -> bool;

  /// Whether this is a type argument ("Str") or a comp one ("1_uz"): exactly one holds.
  SPP_ATTR_NODISCARD auto IsTypeArg() const -> bool;
  SPP_ATTR_NODISCARD auto IsCompArg() const -> bool;

  /// The name of a keyword argument of either kind ("T=Str",
  /// "n=1_uz"), held as a type. Null for a positional one.
  SPP_ATTR_NODISCARD auto KeywordName() const -> Shared<TypeAst> const&;

  /// The value, of whichever kind this argument is.
  SPP_ATTR_NODISCARD auto Value() const -> ExpressionAst*;

  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

private:
  /// The keyword name ("KeywordName").
  Shared<TypeAst> _KeywordName;

  /// Analyse a type value and stamp what it names, so it is read
  /// by identity from a module that never imports it. A "Self"
  /// outside a function body is kept, for the caller
  /// to decide per use; a value naming a generic keeps its own
  /// node and written identity, and is resolved on read instead.
  auto AnalyseTypeVal(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Analyse a comp value: one that folds is checked against its
  /// type's bounds and not analysed further, anything else is
  /// analysed (an operator expression on a copy) against its
  /// parameter's type ("ExpectedCompType"), and every comp
  /// generic it names records the parameter it means
  /// here.
  auto AnalyseCompVal(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Analyse "value" as this argument's comp value is analysed: as an expression of its own, nothing the enclosing one
  /// set up applying to it, against "ExpectedCompType". For the value itself, or a copy of it.
  auto AnalyseCompExpr(
    ExpressionAst &value, ScopeManager &sm,
    CompilerMetaData &meta) const -> void;

  /// Whether the comp value itself is what stage 7 analysed
  /// ("AnalyseCompVal"): not one that folds (never analysed), nor
  /// an operator expression (analysed on a copy, as analysing it
  /// desugars it). Only that is checked again after.
  SPP_ATTR_NODISCARD auto IsCompValAnalysedInPlace(
    Scope const &scope) const -> bool;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::GenericArgumentAst)
