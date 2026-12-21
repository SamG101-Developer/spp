module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.class_attribute_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_compare;
import spp.analyse.utils.type_predicates;
import spp.analyse.utils.type_resolution;
import spp.asts.annotation_ast;
import spp.asts.convention_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, VariableKind);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, ClassAttributeAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, CompilerStage);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// The first borrow written in "type" or, at any depth, its generic arguments (a variant's too, once analysed into
  /// its "Var[Variants=...]"); null for none.
  static auto FirstWrittenBorrow(TypeAst const &type) -> TypeAst const*;

  /// A field's type is never a borrow. One that is only by substitution ("val: T" in the "Some[&Str]" that
  /// "Opt[&Str]" makes) is reported at the borrow written where the instantiation was asked for ("InstantiatedFrom"),
  /// with the field as context: the template is not where the mistake is.
  static auto RequireFieldNotBorrowed(ClassAttributeAst const &attr, ScopeManager const &sm) -> void;
}

auto spp::asts::FirstWrittenBorrow(TypeAst const &type) -> TypeAst const* {
  if (type.GetConvention() != nullptr) { return &type; }
  for (auto const *part : type.TypeParts()) {
    for (auto const *arg : part->GnArgGroup->GetTypeArgs()) {
      if (auto const *found = FirstWrittenBorrow(*arg->TypeVal); found != nullptr) { return found; }
    }
  }
  return nullptr;
}

auto spp::asts::RequireFieldNotBorrowed(ClassAttributeAst const &attr, ScopeManager const &sm) -> void {
  if (not spp::analyse::utils::type_predicates::IsTypeBorrowed(*attr.Type, *sm.CurrentScope)) { return; }
  auto const *const site = attr.Source.OriginalType->GetConvention() == nullptr ? spp::analyse::errors::InstantiatedFrom() : nullptr;
  auto const *const site_type = site != nullptr ? site->To<TypeAst>() : nullptr;
  if (auto const *const written = site_type != nullptr ? FirstWrittenBorrow(*site_type) : nullptr) {
    spp::analyse::utils::common_errors::RequireNotBorrowed(
      *attr.Type, *written, *attr.Source.OriginalType, "class field type", sm);
  }
  spp::analyse::utils::common_errors::RequireNotBorrowed(
    *attr.Type, *attr.Source.OriginalType, "class field type", sm);
}

SPP_MOD_BEGIN
spp::asts::ClassAttributeAst::ClassAttributeAst(
  decltype(Annotations) &&annotations,
  decltype(Name) &&name,
  decltype(TokColon) &&tok_colon,
  decltype(Type) &&type,
  decltype(DefaultVal) &&default_val) :
  Annotations(std::move(annotations)),
  Name(std::move(name)),
  TokColon(std::move(tok_colon)),
  Type(std::move(type)),
  DefaultVal(std::move(default_val)) {
  Source.OriginalType = AstClone(Type);
}

spp::asts::ClassAttributeAst::~ClassAttributeAst() = default;

auto spp::asts::ClassAttributeAst::PosStart() const -> std::size_t {
  // Use the "name".
  return Name->PosStart();
}

auto spp::asts::ClassAttributeAst::PosEnd() const -> std::size_t {
  // Use the "type".
  return Type->PosEnd();
}

auto spp::asts::ClassAttributeAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<ClassAttributeAst>(
    AstCloneVec(Annotations),
    AstClone(Name),
    AstClone(TokColon),
    AstClone(Type),
    AstClone(DefaultVal));
  ast->Source.OriginalType = AstClone(Source.OriginalType);
  ast->_Ctx = _Ctx;
  ast->_Scope = _Scope;
  for (auto const &a : ast->Annotations) { a->SetAstCtx(FromPtr(ast.get())); }
  return ast;
}

auto spp::asts::ClassAttributeAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Annotations, "\n");
  SPP_STRING_APPEND_RAW(not Annotations.empty() ? "\n" : "");
  SPP_STRING_APPEND(Name);
  SPP_STRING_APPEND(TokColon).append(" ");
  SPP_STRING_APPEND(Type);
  if (DefaultVal != nullptr) { SPP_STRING_APPEND_RAW(" = "); }
  SPP_STRING_APPEND(DefaultVal);
  SPP_STRING_END;
}

auto spp::asts::ClassAttributeAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Pre-process the AST by calling the base class method
  // and then processing annotations.
  Ast::Stage1_PreProcess(ctx);
  for (auto const &a : Annotations) { a->SetAstCtx(*this); }
}

auto spp::asts::ClassAttributeAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Run the generation steps for the annotations.
  for (auto const &a : Annotations) { a->Stage2_GenTopLvlScopes(sm, meta); }

  // Create a variable symbol for this attribute in the
  // current scope (class scope).
  auto sym = MakeShared<VariableSymbol>(
    Name, Type, sm.CurrentScope, VariableKind::Attribute);
  sm.CurrentScope->AddVarSymbol(std::move(sym));
}

auto spp::asts::ClassAttributeAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  //
  for (auto const &a : Annotations) { a->Stage4_ResolveDeclarations(sm, meta); }
  sm.CurrentScope->FindVarSymbol(FromPtr(Name.get()), true)->VisibilityFrom = this;
}

auto spp::asts::ClassAttributeAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;
  using type_resolution::SelfPolicy;
  for (auto const &a : Annotations) { a->Stage5_LoadSupScopes(sm, meta); }

  // What a default may hold is limited, because it is
  // copied into every object initializer that leaves
  // the attribute out. Checked before the analysis below
  // rewrites it.
  RaiseIf<SppInvalidDefaultValueError>(
    DefaultVal != nullptr and not DefaultVal->IsAllowedInDefault(),
    ERR_ARGS(*DefaultVal, "attribute", "object initializer"));

  // Check the type is valid before scopes are attached.
  Type = type_resolution::AnalyseWrittenType(
    *Type, sm, meta, Type->IsSelfType() ? SelfPolicy::kKeep : SelfPolicy::kSubstitute);
  sm.CurrentScope->FindVarSymbol(FromPtr(Name.get()))->Type = Type;

  // Ensure that the field type doesn't have a convention.
  RequireFieldNotBorrowed(*this, sm);
}

auto spp::asts::ClassAttributeAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // This can be reached via stage 4 generic substitution,
  // so prevent that.
  if (meta.CurrentStage == CompilerStage::kAnalyseSemantics) {
    for (auto const &a : Annotations) { a->Stage7_AnalyseSemantics(sm, meta); }
  }

  const auto var_sym = sm.CurrentScope->FindVarSymbol(FromPtr(Name.get()));
  Type->Stage7_AnalyseSemantics(sm, meta);
  if (not Type->IsSelfType()) {
    RequireFieldNotBorrowed(*this, sm);
    common_errors::RequireNoDynByValue(*Type, *Source.OriginalType, "class field type", *sm.CurrentScope);

    // An attribute holds a value of its type, judged as written: an instance's "t: T" is judged where its argument
    // is chosen, as a value holding it ("let c: C[A]"); naming "C[A]" holds none ("B[C[A]]").
    if (meta.CurrentStage >= CompilerStage::kPreAnalyseSemantics) {
      common_errors::RequireNotAbstractByValue(*Type, *Source.OriginalType, *sm.CurrentScope, false, FromPtr(Source.OriginalType.get()));
    }
  }
  var_sym->Type = Type;

  if (meta.CurrentStage != CompilerStage::kAnalyseSemantics) { return; }
  if (DefaultVal != nullptr) {
    DefaultVal->Stage7_AnalyseSemantics(sm, meta);
    // Make sure the default's inferred type matches the
    // attribute's type; it is only spelled out for the error.
    if (not type_compare::Assignable(
      TypeRef::Of(*Type, *sm.CurrentScope), DefaultVal->InferTypeRef(sm, meta),
      *sm.CurrentScope, *sm.CurrentScope)) {
      const auto default_type = DefaultVal->InferType(sm, meta);
      Raise<SppTypeMismatchError>(ERR_ARGS(*Source.OriginalType, *Type, *DefaultVal, *default_type));
    }
  }
}

auto spp::asts::ClassAttributeAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // If there is a default value, check it for memory errors, as a
  // body of its own, in a flow of its own: it is in no function's.
  IMPORT_UTILS;
  if (DefaultVal == nullptr) { return; }
  const auto _flow = memory_state::BodyFlow(*sm.CurrentScope);
  DefaultVal->Stage8_CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(
    *DefaultVal, *DefaultVal, sm, meta);
}

SPP_MOD_END
