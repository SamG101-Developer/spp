module;
#include <spp/macros.hpp>

export module spp.asts.class_prototype_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.sup_member_ast;
import spp.asts.mixins.visibility_enabled_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ClassPrototypeAst);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct ClassImplementationAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TypeStatementAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);

/// The prototype of a class, defining its structure: its name
/// and any generic parameters. The attributes are defined in
/// the implementation ast, making the scoping rules easier.
SPP_EXP_CLS struct spp::asts::ClassPrototypeAst final : Ast, ModuleMemberAst, SupMemberAst, mixins::VisibilityAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(ClassPrototypeAst);

  /// The annotations applied to this class prototype.
  /// Typically, access modifiers in this context.
  Vec<Unique<AnnotationAst>> Annotations;

  /// The "cls" keyword starting the class prototype.
  Unique<TokenAst> TokCls;

  /// Optional "!zero_type" annotation, indicating the class is
  /// guaranteed to occupy no storage. Layout only: the class
  /// still moves unless it is also "Copy".
  AnnotationAst *ZeroTypeAnnotation;

  /// The "!smart_pointer" annotation, if the class has one: its layout
  /// is checked against it (stage 7).
  AnnotationAst *SmartPointerAnnotation = nullptr;

  /// Optional "!ffi" annotation: the class mirrors a C struct, so
  /// it takes the C convention unless "!conv" names another, and
  /// every attribute has to be one C can hold.
  AnnotationAst *FfiAnnotation;

  /// Optional "!conv" annotation, naming the convention the class
  /// is laid out by (its symbol's "DeclaredAbi").
  AnnotationAst *ConvAnnotation;

  /// The name used to refer to the class, which must be unique
  /// within the scope.
  Shared<TypeAst> Name;

  /// An optional generic parameter group, defining generic
  /// types the class can use.
  Shared<GenericParameterGroupAst> GnParamGroup;

  /// The class attributes defined on the class prototype: the
  /// properties accessible through instances of the class.
  Unique<ClassImplementationAst> Impl;

  ClassPrototypeAst(
    decltype(Annotations) &&annotations,
    decltype(TokCls) &&tok_cls,
    decltype(Name) name,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(Impl) &&impl);

  ~ClassPrototypeAst() override;

  /// Pre-process the annotations and body, and write each type an "!extends"
  /// gives as an empty "sup" block over this class, after it in "ctx".
  auto Stage1_PreProcess(Opt<Ast&> ctx) -> void override;

  auto Stage2_GenTopLvlScopes(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage3_GenTopLvlAliases(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage4_ResolveDeclarations(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage5_LoadSupScopes(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage6_PreAnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage10_PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto Stage11_CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// Work out the attributes, unless that has begun: their types, and that no
  /// two share a name. One read while that runs is read as it is written.
  auto AskFields(ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// "AskFields", for what cannot do without them (a value of the class, its
  /// size): asked for at "site" while that runs, they depend on themselves (E3).
  auto RequireFields(Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  SPP_ATTR_NODISCARD auto FieldsPart() const -> analyse::utils::on_demand::DeclPart const& { return _FieldsPart; }

  /// Check that the class does not hold itself by value, directly or through
  /// what it holds, unless that is done (E15). Apart from "AskFields", as it
  /// reads other classes' attributes.
  auto AskHoldsNoSelf(ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  SPP_ATTR_NODISCARD auto GetClsSymbol() const -> Shared<TypeSymbol>;

  auto FillLlvmLayout(ScopeManager const &sm, TypeSymbol const &type_sym, codegen::LlvmCtx const &ctx) const -> void;

private:
  Shared<TypeSymbol> _ClsSymbol;

  analyse::utils::on_demand::DeclPart _FieldsPart;

  analyse::utils::on_demand::DeclPart _HoldsNoSelfPart;

  auto _AnalyseFields(ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto _GenerateSymbols(ScopeManager &sm) -> TypeSymbol*;

  /// Check a "!smart_pointer" class's layout (E136): its first
  /// generic parameter "T" is held by exactly one attribute, whose
  /// type is exactly "NonNull[T]", and by no other.
  auto _CheckSmartPointerLayout(ScopeManager const &sm) const -> void;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::ClassPrototypeAst)
