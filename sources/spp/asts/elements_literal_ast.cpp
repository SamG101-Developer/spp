module;
#include <spp/macros.hpp>

module spp.asts.elements_literal_ast;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.analyse.utils.type_predicates;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.utils.ice;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::ElementsLiteralAst::ElementsLiteralAst() = default;
spp::asts::ElementsLiteralAst::~ElementsLiteralAst() = default;

auto spp::asts::ElementsLiteralAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using namespace spp::analyse::utils;
  const auto _build = memory_state::ValueBuild(*sm.CurrentScope);

  // An empty tuple spread has no element to be evaluated by.
  Ast::CheckMemory(sm, meta);
  for (auto *const elem : Elements()) {
    elem->CheckMemory(sm, meta);
    mem_utils::MoveIntoBuild(*elem, *elem, sm, meta);
    mem_utils::PassLoans(*elem, sm, meta);
  }
}

auto spp::asts::ElementsLiteralAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  return _Type != nullptr ? _Type : _BuildType(sm, meta);
}

auto spp::asts::ElementsLiteralAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  return TypeRef::Of(*InferType(sm, meta), *sm.CurrentScope);
}

auto spp::asts::ElementsLiteralAst::SettleType(
  Shared<TypeAst> type) -> void {
  _Type = std::move(type);
}

auto spp::asts::ElementsLiteralAst::SettledType() const -> Shared<TypeAst> const& {
  return _Type;
}

auto spp::asts::ElementsLiteralAst::_BuildArrayType(
  TypeAst const &elem_type, Unique<ExpressionAst> size,
  ScopeManager &sm, CompilerMetaData &meta) const -> Shared<TypeAst> {
  // Analysing it makes the instance: the first "Arr[S32, 3_uz]" in a program
  // has no symbol until then.
  auto type = generate::common_types::ArrayType(
    PosStart(), AstClone(&elem_type), std::move(size));
  type->Analyse(sm, meta);
  return type;
}

auto spp::asts::ElementsLiteralAst::_ArraySlotType(
  ScopeManager const &sm, CompilerMetaData const &meta) -> Shared<TypeAst> {
  auto const &target = meta.AssignmentTargetType;
  if (target == nullptr) { return nullptr; }
  const auto kind = TypeRef::ForKindCheck(*target, *sm.CurrentScope);
  return analyse::utils::type_predicates::IsTypeArray(kind, *sm.CurrentScope)
    ? target->LastTypePart()->GnArgGroup->At("T")->TypeVal
    : nullptr;
}

auto spp::asts::ElementsLiteralAst::_CompTimeElems(
  Vec<Unique<ExpressionAst>> const &elems, ScopeManager &sm,
  CompilerMetaData &meta) -> Vec<Unique<ExpressionAst>> {
  auto out = Vec<Unique<ExpressionAst>>();
  for (auto const &elem : elems) {
    elem->QueryCompTime(sm, meta);
    SPP_ASSERT(meta.CompTimeResult != nullptr);
    out.emplace_back(std::move(meta.CompTimeResult));
  }
  return out;
}

SPP_MOD_END
