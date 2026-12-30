module;
#include <spp/macros.hpp>

export module spp.analyse.utils.type_resolution;
import spp.analyse.scopes.substitution;
import spp.analyse.scopes.type_key;
import spp.asts.meta.compiler_meta_data;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::analyse::utils::generic_inference, struct Evidence);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericArgumentAst);
use(spp::asts, struct GenericArgumentGroupAst);
use(spp::asts, struct GenericParameterAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct TypeAst);

use_alias(spp::analyse::scopes, ExprSubst);
use_alias(spp::analyse::scopes, GenericSubst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::analyse::utils::type_resolution {
  /// Whether "AnalyseWrittenType" replaces "Self" from the scope, or leaves it
  /// for a caller that decides per use what it stands for (function parameter
  /// and return types).
  SPP_EXP_CLS enum class SelfPolicy {
    kSubstitute, ///< Substitute "self" parts from the current scope.
    kKeep, ///< Leave the "self" parts alone for the calling context to handle.
  };

  /// A type analysis pipe and symbol retrieval. Handles all the
  /// common analysis for a type - checking it exists, qualifying,
  /// Self handling, general analysis etc. Use this when an AST
  /// needs to analyse a TypeAst field.
  SPP_EXP_FUN auto AnalyseWrittenType(
    TypeAst const &written, ScopeManager &sm, CompilerMetaData &meta,
    SelfPolicy self = SelfPolicy::kSubstitute) -> Shared<TypeAst>;

  /// "AnalyseWrittenType" for a type whose unwritten generic
  /// arguments a use site has evidence for ("Evidence"): an object
  /// initializer's attributes, a destructure's subject. "Self" is
  /// substituted first, without analysis: the substitution is a
  /// copy, which would not carry the evidence.
  SPP_EXP_FUN auto AnalyseInferredType(
    TypeAst const &written, generic_inference::Evidence &&evidence,
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst>;

  /// Record on a written type the identity "sym" (what it
  /// names) stands for wherever it is read ("NameTypeIdOf"),
  /// unless it records one already. The one rule for every
  /// type stamped: a parameter is that parameter, a binding
  /// the parameter it binds; an alias is itself (read through
  /// to its target where read, so one stamped before its
  /// target resolves is not frozen to the target's template);
  /// anything else is what it is. A bare template records
  /// nothing: it is not a type until its arguments are filled.
  SPP_EXP_FUN auto StampType(
    TypeAst const &type, TypeSymbol const &sym) -> void;

  /// "StampType" for a comp name: a comp parameter, or a
  /// binding of one, records that parameter.
  SPP_EXP_FUN auto StampComp(
    IdentifierAst const &name, VariableSymbol const &sym) -> void;

  /// Record on every part of a type what it names here
  /// ("StampType", "StampComp"): "Vec[T]" records "T"'s
  /// parameter and "Vec"'s template, a comp argument its
  /// names. A copy read again from any other scope then
  /// resolves through the written identities, not by its
  /// spelling.
  SPP_EXP_FUN auto StampTypeParts(
    TypeAst const &type, Scope const &scope) -> void;

  /// "StampTypeParts" for the concrete precompiled types
  /// ("Bool", "S32", "&StrView", ...), read from the global
  /// scope once std's classes and aliases exist (after stage
  /// 3). They are built from text before any symbol is, so
  /// they record nothing until then; every copy made of one
  /// afterwards carries what it records. Rebuilt each compile
  /// ("InitTypes"), so nothing recorded outlives the compile's
  /// symbols.
  SPP_EXP_FUN auto StampPrecompiledTypes(
    ScopeManager &sm) -> void;

  /// Record the templates a reader with no scope compares against
  /// ("TEMPLATE_SYMBOLS": "Tup", "Var", the function types, and "Void").
  /// Classes, so readable once the top-level scopes exist: before anything is
  /// keyed against them, as a variant keyed before "Var" is known would not be
  /// normalised.
  SPP_EXP_FUN auto StampPrecompiledTemplates(
    Scope const &global) -> void;

  /// "StampTypeParts" for a comp value: every comp name in
  /// it, nested ones included ("n + 1", a pack's elements),
  /// and the types its constants are named through.
  SPP_EXP_FUN auto StampCompParts(
    ExpressionAst const &value, Scope const &scope) -> void;

  /// The parameter that each argument in "args" bind to in
  /// parallel; a keyword arg for parameter names, the next
  /// type/comp available for positional.
  SPP_EXP_FUN auto ParamsBoundByArgs(
    Span<Unique<GenericArgumentAst> const> args,
    Span<Unique<GenericParameterAst> const> params) -> Vec<GenericParameterAst*>;

  /// "ParamsBoundByArgs" against a filtered list of parameters
  /// ("GetCompParams").
  SPP_EXP_FUN auto ParamsBoundByArgs(
    Span<Unique<GenericArgumentAst> const> args,
    Span<GenericParameterAst* const> params) -> Vec<GenericParameterAst*>;

  /// A type read with "sub" ("ExprSubst"): keyed where written,
  /// its bindings applied ("SubstituteTypeId"), and named from
  /// that identity where read ("TypeAstOf"). A type that does
  /// not resolve is kept as written.
  SPP_EXP_FUN auto ReadType(
    TypeAst const &written, ExprSubst const &sub) -> Shared<TypeAst>;

  /// The type of a value a "cmp" function's body makes, as the call being
  /// evaluated has it: the body is the template's, so it says "Fr[n]" where the
  /// call's is "Fr[4]" ("CompilerMetaData::CompTimeGns"). Analysed, as that
  /// instance may not be made yet.
  SPP_EXP_FUN auto ReadCompTimeType(
    Shared<TypeAst> const &written, ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst>;

  /// "ReadType" for a comp value: by its identity where it has
  /// one; else, holding an opaque part ("Self::mo_seq_cst", a
  /// call), as an expression ("ReadExpr"), whose types and comp
  /// names are read by identity too. A name with no identity
  /// (a local) is kept as written.
  SPP_EXP_FUN auto ReadComp(
    ExpressionAst const &written, ExprSubst const &sub) -> Shared<ExpressionAst>;


  /// "ReadTypeDefault" for a comp parameter's default, read as
  /// written ("GenericParameterAst::CompDefault": analysing
  /// it desugars its operators) ("ReadComp"). Null when there is
  /// no default.
  SPP_EXP_FUN auto ReadCompDefault(
    GenericParameterAst const &param, GenericSubst bindings,
    Scope const &written_in, Scope const &read_in) -> Shared<ExpressionAst>;

  /// "args" as the instantiation they name would record them:
  /// one per parameter, in parameter order, named after it -
  /// a keyword argument where given, else the next positional
  /// one ("ParamsBoundByArgs"), else the parameter's default,
  /// read where the parameters are declared ("decl_scope") with
  /// what is named so far bound. What keying an instantiation
  /// not made yet reads its arguments as ("Scope::TypeKey").
  /// A pack's elements stay positional, after the others. Empty
  /// when a default does not resolve.
  SPP_EXP_FUN auto RecordedArgsFor(
    GenericArgumentGroupAst const &args, GenericParameterGroupAst const &params,
    Scope const &scope, Scope const &decl_scope) -> Vec<Unique<GenericArgumentAst>>;
}
