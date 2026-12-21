module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.generic_parameter_group_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.order_utils;
import spp.analyse.utils.type_resolution;
import spp.asts.generic_parameter_ast;
import spp.asts.generic_parameter_type_constraints_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.orderable_ast;
import spp.asts.utils.ast_utils;
import spp.asts.utils.orderable;
import spp.lex.tokens;
import spp.utils.ptr;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, BumpTypeStructureGeneration);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::GenericParameterGroupAst::NewEmpty() -> Unique<GenericParameterGroupAst> {
  return MakeUnique<GenericParameterGroupAst>(
    nullptr, decltype(Params)(), nullptr);
}

auto spp::asts::GenericParameterGroupAst::NewEmptyShared() -> Shared<GenericParameterGroupAst> {
  return MakeShared<GenericParameterGroupAst>(
    nullptr, decltype(Params)(), nullptr);
}

spp::asts::GenericParameterGroupAst::GenericParameterGroupAst(
  decltype(TokL) &&tok_l,
  decltype(Params) &&params,
  decltype(TokR) &&tok_r) :
  TokL(std::move(tok_l)),
  Params(std::move(params)),
  TokR(std::move(tok_r)) {
}

spp::asts::GenericParameterGroupAst::~GenericParameterGroupAst() = default;

auto spp::asts::GenericParameterGroupAst::PosStart() const -> std::size_t {
  // Use the "[" token.
  return TokL != nullptr ? TokL->PosStart() : Params.empty() ? 0 : Params.front()->PosStart();
}

auto spp::asts::GenericParameterGroupAst::PosEnd() const -> std::size_t {
  // Use the "]" token.
  return TokR != nullptr ? TokR->PosEnd() : Params.empty() ? 0 : Params.back()->PosEnd();
}

auto spp::asts::GenericParameterGroupAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<GenericParameterGroupAst>(
    AstClone(TokL),
    AstCloneVec(Params),
    AstClone(TokR));
}

auto spp::asts::GenericParameterGroupAst::ToString() const -> Str {
  SPP_STRING_START;
  if (not Params.empty()) {
    SPP_STRING_APPEND_RAW("[");
    SPP_STRING_EXTEND(Params, ", ");
    SPP_STRING_APPEND_RAW("]");
  }
  SPP_STRING_END;
}

auto spp::asts::GenericParameterGroupAst::GetOptionalParams() const -> Vec<GenericParameterAst*> {
  return Params
    | genex::views::filter([](auto const &param) { return param->IsOptional(); })
    | genex::views::transform([](auto const &param) { return param.get(); })
    | genex::to<Vec>();
}

auto spp::asts::GenericParameterGroupAst::GetVariadicParam() const -> GenericParameterAst* {
  // The first (and only valid) variadic parameter of the group's own.
  for (auto const &p : Params) {
    if (p->IsVariadic() and not p->IsInherited) { return p.get(); }
  }
  return nullptr;
}

auto spp::asts::GenericParameterGroupAst::GetCompParams() const -> Vec<GenericParameterAst*> {
  // Filter by the kind of parameter.
  return Params
    | genex::views::filter([](auto const &param) { return param->IsCompParam(); })
    | genex::views::transform([](auto const &param) { return param.get(); })
    | genex::to<Vec>();
}

auto spp::asts::GenericParameterGroupAst::ParamIdNamed(
  const spp::utils::InternedId name) const -> Opt<std::uint64_t> {
  for (auto const &param : Params) {
    if (param->ParamId() != 0 and param->Name->As<TypeIdentifierAst>()->NameId() == name) { return param->ParamId(); }
  }
  return Nullopt;
}

auto spp::asts::GenericParameterGroupAst::GetTypeParams() const -> Vec<GenericParameterAst*> {
  // Filter by the kind of parameter.
  return Params
    | genex::views::filter([](auto const &param) { return param->IsTypeParam(); })
    | genex::views::transform([](auto const &param) { return param.get(); })
    | genex::to<Vec>();
}

auto spp::asts::GenericParameterGroupAst::OptionalToRequired() const -> Unique<GenericParameterGroupAst> {
  // Convert all optional parameters to required parameters.
  auto new_params = Vec<Unique<GenericParameterAst>>();
  for (auto const &p : Params) {
    if (p->IsOptional()) {
      auto required = MakeUnique<GenericParameterAst>(
        nullptr, nullptr, AstClone(p->Name), AstClone(p->TypeConstraints),
        nullptr, AstClone(p->CompType), nullptr, AstClone(p->CompConstraint),
        nullptr, nullptr, nullptr);
      required->ShareParamId(*p);
      new_params.emplace_back(std::move(required));
    }
    else {
      new_params.emplace_back(AstClone(p));
    }
  }

  return MakeUnique<GenericParameterGroupAst>(
    nullptr, std::move(new_params), nullptr);
}

auto spp::asts::GenericParameterGroupAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Checked here rather than at stage 7, where the rest of
  // this group's validation lives, because the parameters
  // register their symbols in the loop below. Two parameters
  // sharing a name register twice, and analysis then carries
  // on for another five stages over a scope whose symbol
  // table already disagrees with the source - which surfaced
  // as an unrelated failure in whichever file was analysed
  // next, rather than as the duplicate that caused it.
  const auto duplicate_names = Params
    | genex::views::transform([](auto const &x) { return x->Name.get(); })
    | genex::to<Vec>()
    | genex::views::duplicates({}, genex::meta::deref)
    | genex::to<Vec>();

  RaiseIf<SppIdentifierDuplicateError>(
    not duplicate_names.empty(),
    ERR_ARGS(*duplicate_names[0], *duplicate_names[1], "generic parameter"));

  // Run the generation steps on the parameters in the group.
  for (auto const &p : Params) { p->Stage2_GenTopLvlScopes(sm, meta); }
}

auto spp::asts::GenericParameterGroupAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Run the type qualifier steps on each parameter in the group.
  for (auto const &p : Params) { p->Stage4_ResolveDeclarations(sm, meta); }

  // Do the constraints after all the parameters are qualified.
  // This is because of external generic symbols using unqualified
  // types when analysing generically substituted constraint types.
  // An inherited parameter's constraints were copied from its "sup"
  // block before they were qualified there, so they are qualified
  // here too; it declares no symbol, so has nothing to attach to.
  for (auto const &p : GetTypeParams()) {
    p->TypeConstraints->Stage4_ResolveDeclarations(sm, meta);
    if (p->IsInherited) { continue; }

    // The constraints are recorded on the generic's symbol; the scopes of the types they name become its super scopes
    // once every alias is resolved ("sup_attachment::AttachGnConstraintScopes"), as one written through an alias ("T:
    // S32") names an instance made only then.
    const auto dummy_scopes = p->GetDummyScopes();
    dummy_scopes[0]->LinkedTypeSymbol->TypeConstraints = AstCloneVecShared(
      p->TypeConstraints->Constraints);
  }
}

auto spp::asts::GenericParameterGroupAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Duplicate parameter names are caught at stage 2, before
  // the symbols are registered.
  const auto unordered_params = order_utils::DoOrderParams(Params
    | genex::views::ptr
    | genex::views::cast_dynamic<mixins::OrderableAst*>
    | genex::to<Vec>());

  // Mark copyable generics. An inherited one resolves to its
  // "sup" block's symbol, or in an instantiation of the block
  // to the bound argument's, which is not this group's to mark.
  for (auto const &p : GetTypeParams()) {
    if (p->IsInherited) { continue; }
    for (auto const &constraint : p->TypeConstraints->Constraints) {
      const auto constraint_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(constraint.get()));
      if (constraint_sym->IsCopyable()) {
        const auto generic_sym = sm.CurrentScope->FindTypeSymbol(FromPtr(p->Name.get()));
        generic_sym->Markers.Copyable = true;
      }
    }
  }

  // Check the parameters are in the correct order.
  RaiseIf<SppOrderInvalidError>(
    not unordered_params.empty(),
    ERR_ARGS(
      unordered_params[0].first, *unordered_params[0].second,
      unordered_params[1].first, *unordered_params[1].second));

  // Run the semantic analysis steps on each parameter in the group.
  for (auto const &p : Params) { p->Stage7_AnalyseSemantics(sm, meta); }
}

auto spp::asts::GenericParameterGroupAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Run the code generation steps on each parameter in the group.
  for (auto const &p : Params) { p->Stage11_CodeGen(sm, meta, ctx); }
  return nullptr;
}

SPP_MOD_END
