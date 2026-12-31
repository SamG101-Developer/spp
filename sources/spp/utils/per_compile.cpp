module;
#include <spp/macros.hpp>

module spp.utils.per_compile;
import spp.utils.types;
import std;

namespace spp::utils {
  /// Made on first use: a "PerCompile" can be made before "main".
  static auto Registered() -> Vec<PerCompileBase*>&;
}

auto spp::utils::Registered() -> Vec<PerCompileBase*>& {
  static auto registered = Vec<PerCompileBase*>();
  return registered;
}

SPP_MOD_BEGIN
spp::utils::PerCompileBase::PerCompileBase() {
  Registered().push_back(this);
}

SPP_MOD_END

auto spp::utils::EmptyPerCompile() -> void {
  for (auto *const held : Registered()) { held->Empty(); }
}
