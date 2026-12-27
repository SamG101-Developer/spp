module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.scopes.instances;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.symbols;
import spp.asts.class_prototype_ast;
import spp.asts.function_prototype_ast;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, FunctionPrototypeAst);

SPP_MOD_BEGIN
spp::analyse::scopes::ClsInstance::ClsInstance() = default;

spp::analyse::scopes::ClsInstance::~ClsInstance() = default;

spp::analyse::scopes::FnInstance::FnInstance() = default;

spp::analyse::scopes::FnInstance::~FnInstance() = default;

spp::analyse::scopes::InstanceStore::InstanceStore() = default;

spp::analyse::scopes::InstanceStore::~InstanceStore() = default;

auto spp::analyse::scopes::FnInstance::OutermostRequest() const -> FnInstance const* {
  auto const *made = this;
  while (made->RequestedBy != nullptr and made->RequestedBy->RequiredAt != nullptr) { made = made->RequestedBy; }
  return made;
}

auto spp::analyse::scopes::InstanceStore::Of(TypeSymbol &tmpl) -> InstanceList<ClsInstance>& {
  if (tmpl.Instances == nullptr) { tmpl.Instances = &_Classes.emplace_back(); }
  return *tmpl.Instances;
}

auto spp::analyse::scopes::InstanceStore::Of(FunctionPrototypeAst &tmpl) -> InstanceList<FnInstance>& {
  if (tmpl.Instances == nullptr) { tmpl.Instances = &_Functions.emplace_back(); }
  return *tmpl.Instances;
}

auto spp::analyse::scopes::InstanceStore::Enqueue(FnInstance &made) -> void {
  _Queue.emplace_back(&made);
}

auto spp::analyse::scopes::InstanceStore::TakeNext() -> FnInstance* {
  return _Next < _Queue.size() ? _Queue[_Next++] : nullptr;
}

SPP_MOD_END
