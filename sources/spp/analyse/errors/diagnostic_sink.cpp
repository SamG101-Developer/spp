module;
#include <spp/macros.hpp>

module spp.analyse.errors.diagnostic_sink;
import spp.analyse.errors.semantic_error;
import spp.utils.types;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, Ast);

namespace spp::analyse::errors::diagnostic_sink {
  namespace {
    /// [CHECKED]
    /// The state is the struct that holds all the diagnostic
    /// info for the build, that accumulates and will be used
    /// for IntelliJ error reporting,
    struct State {
      bool Enabled = false;
      Vec<SemanticError> Errors;
      Set<Ast const*> Poisoned;
    };
  }

  /// The singleton instance of the State, used in all the
  /// diagnostic methods. Shared on all calls.
  static auto Current() -> State&;
}

/// [CHECKED]
auto spp::analyse::errors::diagnostic_sink::Current() -> State& {
  static auto state = State();
  return state;
}

auto spp::analyse::errors::diagnostic_sink::Enable(
  const bool enabled) -> void {
  // Mark the static sink as enabled.
  Current().Enabled = enabled;
}

auto spp::analyse::errors::diagnostic_sink::IsEnabled() -> bool {
  // Check if the state has been enabled for usage.
  return Current().Enabled;
}

auto spp::analyse::errors::diagnostic_sink::Report(
  SemanticError const &error, Opt<Ast const&> member) -> void {
  // Add the error into the list, and poison the member. A declaration's part
  // that failed where another member read it fails again on its own turn: that
  // is one error.
  const auto same = [text = Str(error.what())](SemanticError const &e) { return e.what() == text; };
  if (not genex::any_of(Current().Errors, same)) { Current().Errors.emplace_back(error); }
  if (member.has_value()) { Current().Poisoned.insert(ToPtr(member)); }
}

auto spp::analyse::errors::diagnostic_sink::Recover(
  Opt<Ast const&> member, const FuncRef<void()> check) -> bool {
  if (not IsEnabled()) {
    check();
    return true;
  }
  try {
    check();
    return true;
  }
  catch (SemanticError const &e) {
    Report(e, member);
    return false;
  }
}

auto spp::analyse::errors::diagnostic_sink::IsPoisoned(
  Opt<Ast const&> member) -> bool {
  // Check if this member has been marked as poisoned.
  return member.has_value() and Current().Poisoned.contains(ToPtr(member));
}

auto spp::analyse::errors::diagnostic_sink::Collected()
  -> Vec<SemanticError> const& {
  // Getter for the errors, for json for the IDEA plugin.
  return Current().Errors;
}

auto spp::analyse::errors::diagnostic_sink::HasErrors()
  -> bool {
  // If the errors list is not empty, 1 or more have been
  // raised.
  return not Current().Errors.empty();
}

auto spp::analyse::errors::diagnostic_sink::Clear() -> void {
  Current().Errors.clear();
  Current().Poisoned.clear();
}
