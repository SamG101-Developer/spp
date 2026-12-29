module;
#include <spp/macros.hpp>

export module spp.asts.generic_parameter_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.declared_type;
import spp.asts.utils.orderable;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(GenericParameterAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct CompConstraintAtom);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct GenericParameterTypeConstraintsAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// A generic parameter on a class, function, superimposition
/// etc: a type ("T", "T: Copy", "T = Str", "..Ts") or a compile
/// time value ("cmp n: USize", "cmp n: USize and n > 0_uz",
/// "cmp n: USize = 1_uz", "cmp ..n: USize"). A comp parameter is
/// one with a "CompType"; a variadic one has a "TokEllipsis", and
/// an optional one a default of its kind.
SPP_EXP_CLS struct spp::asts::GenericParameterAst final : Ast, mixins::OrderableAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(GenericParameterAst);

  /// The "cmp" token of a comp parameter. Null for a type one.
  Unique<TokenAst> TokCmp;

  /// The ".." token of a variadic parameter, which can accept
  /// multiple values. Null otherwise.
  Unique<TokenAst> TokEllipsis;

  /// The name of the generic parameter, used to refer to it
  /// inside the generic type.
  Shared<TypeAst> Name;

  /// The inline constraints of a type parameter. In "fun
  /// func[T: Copy]()", "Copy" constrains "T". Null for a comp
  /// parameter.
  Unique<GenericParameterTypeConstraintsAst> TypeConstraints;

  /// The ":" token separating a comp parameter's name from its
  /// type. Null for a type parameter.
  Unique<TokenAst> TokColon;

  /// The type of a comp parameter, such as "I32" or "F64", as
  /// the type must be known at compile time. Null for a type
  /// parameter.
  utils::DeclaredType CompType;

  /// "CompType" read where it was last read ("In", as "Of" was then):
  /// what every comp argument naming this parameter is analysed
  /// against ("comp_generics::ExpectCompParamTypes"). Null where the
  /// type is not concrete ("cmp n: T").
  struct CompTypeRead {
    analyse::scopes::Scope const *In = nullptr;
    TypeAst const *Of = nullptr;
    Shared<analyse::scopes::TypeRef> Ref;
  };
  mutable CompTypeRead CompTypeReadCache;

  /// The "and" token separating a comp parameter's type from
  /// its constraint. Null when it has none.
  Unique<TokenAst> TokAnd;

  /// The constraint of a comp parameter, a Bool comp-time
  /// expression over its group's parameters: "n > 0_uz" in
  /// "cmp n: USize and n > 0_uz". Everything after the first
  /// "and" is this one expression. Null when it has none, and
  /// for a type parameter. Stays as written (a copy is analysed):
  /// its atoms are parts of it, so copies of the parameter share it.
  Shared<ExpressionAst> CompConstraint;

  /// The "=" token separating an optional parameter from its
  /// default. Null otherwise.
  Unique<TokenAst> TokAssign;

  /// The default of an optional type parameter, used if the
  /// argument is not provided.
  Shared<TypeAst> TypeDefault;

  /// The default of an optional comp parameter, used if the
  /// argument is not provided. Stays as written (a copy is
  /// analysed): a use reads it in its own terms.
  Shared<ExpressionAst> CompDefault;

  /// Whether the parameter was copied onto a method from its enclosing
  /// "sup" block. The method binds it per instantiation like its own, but
  /// it names the block's symbol, so it declares no symbol of its own.
  bool IsInherited = false;

  GenericParameterAst(
    decltype(TokCmp) &&tok_cmp,
    decltype(TokEllipsis) &&tok_ellipsis,
    decltype(Name) name,
    decltype(TypeConstraints) &&constraints,
    decltype(TokColon) &&tok_colon,
    Shared<TypeAst> comp_type,
    decltype(TokAnd) &&tok_and,
    decltype(CompConstraint) comp_constraint,
    decltype(TokAssign) &&tok_assign,
    decltype(TypeDefault) type_default,
    decltype(CompDefault) comp_default);

  ~GenericParameterAst() override;

  /// Whether this is a type parameter ("T") or a comp one ("cmp n: USize"): exactly one holds.
  SPP_ATTR_NODISCARD auto IsTypeParam() const -> bool;
  SPP_ATTR_NODISCARD auto IsCompParam() const -> bool;

  /// Whether this takes the rest of its kind's arguments ("..Ts", "cmp ..ns"), has a default ("T = Str",
  /// "cmp n: USize = 1_uz"), or neither, which every use must give.
  SPP_ATTR_NODISCARD auto IsVariadic() const -> bool;
  SPP_ATTR_NODISCARD auto IsOptional() const -> bool;

  auto Stage2_GenTopLvlScopes(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage4_ResolveDeclarations(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Resolve the default where it is written, if it is not yet: asked for by
  /// a use that leaves the argument out ("site"). One that needs itself
  /// ("cls A[T = B]", "cls B[R = A]") is an error (E3).
  auto AskDefault(Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Resolve a type parameter's constraints, or a comp parameter's type and
  /// constraint, if they are not yet. Ones being resolved now are read as they
  /// are so far.
  auto AskHeader(Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// A comp parameter's constraint atoms, split and keyed with
  /// its header (read through "VariableSymbol::Constraints", which asks
  /// for that). Empty for none and for a type parameter.
  SPP_ATTR_NODISCARD auto GetCompConstraints() const -> Vec<analyse::scopes::CompConstraintAtom> const&;

  SPP_ATTR_NODISCARD auto HeaderPart() const -> analyse::utils::on_demand::DeclPart const& { return _HeaderPart; }

  /// Make this a copy of "that" declaration, which it shares its
  /// identity ("_ParamId") and constraint atoms with, where it was
  /// built rather than cloned.
  auto ShareParamId(GenericParameterAst const &that) -> void;

  /// The parameter's identity ("ParamId"), a type or a comp parameter's alike; 0 until declared (Stage 2).
  SPP_ATTR_NODISCARD auto ParamId() const -> std::uint64_t { return *_ParamId; }

private:
  /// What "AskDefault" and "AskHeader" run, in the declaring scope.
  auto _AnalyseDefault(ScopeManager &sm, CompilerMetaData &meta) -> void;
  auto _AnalyseHeader(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Analyse a comp parameter's constraint, in the scope its group
  /// declares every parameter in: a Bool (E36) of compile-time parts
  /// only (E3). Its atoms were split with its header, as uses need them
  /// before this runs.
  auto _AnalyseCompConstraint(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The parameter's identity ("ParamId"), given the first time it is
  /// declared and shared by every copy of this declaration: a
  /// function's parameters are declared on the "sup" block it is
  /// lowered into and again on the function itself, as copies, and are
  /// one parameter.
  Shared<std::uint64_t> _ParamId = MakeShared<std::uint64_t>(0);

  /// The constraint's atoms, shared as "_ParamId" is: filled by the
  /// first copy whose header is resolved.
  Shared<Vec<analyse::scopes::CompConstraintAtom>> _CompConstraints;

  /// Where the parameter was first declared: a "use" of a class declares the
  /// class's parameters again, in a scope of its own.
  analyse::scopes::Scope *_Scope = nullptr;

  analyse::utils::on_demand::DeclPart _DefaultPart;
  analyse::utils::on_demand::DeclPart _HeaderPart;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::GenericParameterAst)
