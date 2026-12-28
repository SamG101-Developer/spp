module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.held_back;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.comp_generics;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, CompId);
use_alias(spp::analyse::scopes, TypeId);

auto spp::analyse::utils::held_back::CanHoldBack() -> bool {
  return not comp_generics::IsEvaluatingStage();
}

auto spp::analyse::utils::held_back::IsPending(
  const TypeId id) -> bool {
  return id != nullptr and id->HasUnevaluated and CanHoldBack();
}

auto spp::analyse::utils::held_back::IsPending(
  const CompId id) -> bool {
  return id != nullptr and id->HasUnread and CanHoldBack();
}
