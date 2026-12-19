module;
#include <spp/macros.hpp>

export module spp.utils.errors;
import spp.utils.error_formatter;
import spp.utils.types;
import genex;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::utils::errors, struct AbstractError);
use(spp::utils::errors, (typename T) struct AbstractErrorBuilder;);

/// The lowest level error type, the abstract error: contains
/// the key features of an error raised in the S++ compiler;
/// either a syntactic or semantic error as of right now.
SPP_EXP_CLS struct spp::utils::errors::AbstractError : std::runtime_error {
  /// The message's blocks, joined into "FinalMessage". Rendered with it
  /// ("Blocks", "what").
  mutable Vec<Str> Messages;

  /// The whole message: set as the error is raised, or rendered on
  /// first use ("_Render"), as most raised errors are caught and
  /// dropped unread (an overload that does not match).
  mutable Str FinalMessage;

  SPP_ATTR_COLD AbstractError() : std::runtime_error("") {}

  SPP_ATTR_COLD AbstractError(AbstractError const &) = default;

  ~AbstractError() override = default;

  [[nodiscard]]

  /// Override the string ".what()" for C++ compatibility in
  /// the error system.
  auto what() const noexcept -> const char* override {
    if (FinalMessage.empty()) {
      try { _Render(); }
      catch (...) { FinalMessage = "(the error's message could not be rendered)"; }
    }
    return FinalMessage.c_str();
  }

  /// The message's blocks, rendered if they were not yet.
  [[nodiscard]] auto Blocks() const noexcept -> Vec<Str> const& {
    static_cast<void>(what());
    return Messages;
  }

protected:
  /// Render "FinalMessage" from what the error holds, for one raised
  /// without it. None by default.
  virtual auto _Render() const -> void {}
};

/// The abstract error builder: the base class for all error
/// builders. Lots of method to help "build" an error.
SPP_EXP_CLS template <typename T>
struct spp::utils::errors::AbstractErrorBuilder {
  SPP_ATTR_COLD AbstractErrorBuilder() = default;
  virtual ~AbstractErrorBuilder() = default;

  /// Provide the arguments into the error object when
  /// constructing it. Needed for the internal error to exist.
  template <typename... Args> // requires std::constructible_from<T, Args...>
  auto WithArgs(Args &&... args) -> AbstractErrorBuilder& {
    // Provide the arguments to construct the error object.
    _ErrObj = MakeUnique<T>(std::forward<Args>(args)...);
    return *this;
  }

  /// Add a single error formatter to the list. Todo: Rename.
  auto WithErrorFormatter(ErrorFormatter &error_formatter) -> AbstractErrorBuilder& {
    // Add a single error formatter to the list.
    _ErrFormatters.emplace_back(&error_formatter);
    return *this;
  }

  /// Throw the error object, with the combined internal error
  /// object's messages stacked and thrown within the "T" type,
  /// "T" being the actual error type.
  SPP_ATTR_COLD SPP_ATTR_NORETURN
  virtual auto Raise() -> void {
    // Throw the error object. Terminated with an explicit reset: the
    // message is written in colour, so the reset is needed so the
    // console can go back to how it was once s++ is done.
    this->_ErrObj->FinalMessage = (this->_ErrObj->Messages
      | genex::views::join_with('\n')
      | genex::to<Str>()) + "\x1b[0m";
    throw T(*_ErrObj);
  }

protected:
  /// The error object, constructed when args are provided.
  Unique<T> _ErrObj;

  /// The error formatters the builder quotes through (a syntax
  /// error's file). A semantic error quotes each ast through the
  /// file it names, so it needs none.
  Vec<ErrorFormatter*> _ErrFormatters;
};
