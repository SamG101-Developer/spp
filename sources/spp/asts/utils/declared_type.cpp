module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.utils.declared_type;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.type_resolution;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);

SPP_MOD_BEGIN
spp::asts::utils::DeclaredType::DeclaredType(
  Shared<TypeAst> written) :
  Written(std::move(written)) {}

auto spp::asts::utils::DeclaredType::Resolve(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  _Resolved = analyse::utils::type_resolution::AnalyseWrittenType(*Get(), sm, meta);
}

auto spp::asts::utils::DeclaredType::ResolveKeepingSelf(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using analyse::utils::type_resolution::SelfPolicy;
  _Resolved = analyse::utils::type_resolution::AnalyseWrittenType(*Get(), sm, meta, SelfPolicy::kKeep);
}

auto spp::asts::utils::DeclaredType::ResolveAs(
  Shared<TypeAst> type) -> void {
  _Resolved = std::move(type);
}

auto spp::asts::utils::DeclaredType::Instantiate(
  Shared<TypeAst> type, const analyse::scopes::TypeId id) -> void {
  _Resolved = std::move(type);
  _InstanceId = id;
}

auto spp::asts::utils::DeclaredType::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // An instance made early reaches this before "Resolve".
  if (_Resolved == nullptr) { _Resolved = AstCloneShared(Written); }
  _Resolved->Stage7_AnalyseSemantics(sm, meta);
}

auto spp::asts::utils::DeclaredType::Get() const -> Shared<TypeAst> const& {
  return _Resolved != nullptr ? _Resolved : Written;
}

auto spp::asts::utils::DeclaredType::In(
  Scope const &scope) const -> TypeRef {
  return TypeRef::Of(*Get(), scope);
}

auto spp::asts::utils::DeclaredType::IdIn(
  Scope const &scope) const -> analyse::scopes::TypeId {
  return _InstanceId != nullptr ? _InstanceId : scope.TypeIdOf(*Get());
}

auto spp::asts::utils::DeclaredType::InstanceId() const -> analyse::scopes::TypeId {
  return _InstanceId;
}

auto spp::asts::utils::DeclaredType::Clone() const -> DeclaredType {
  auto copy = DeclaredType(AstCloneShared(Written));
  copy._Resolved = AstCloneShared(_Resolved);
  return copy;
}

SPP_MOD_END
