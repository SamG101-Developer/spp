module;
#include <spp/macros-platforms.hpp>
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

export module spp.analyse.errors.semantic_error_builder;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.utils.error_formatter;
import spp.utils.errors;
import spp.utils.ice;
import spp.utils.types;
import colex;
import genex;
import std;

use(spp::asts, struct Ast);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

use_alias(spp::analyse::scopes, Scope);

namespace spp::analyse::errors {
  MSVC_DEVCOM_11096133_CONSTRAINT_LEXICAL_EQ
  SPP_EXP_CLS template <typename T> requires std::derived_from<T, spp::analyse::errors::SemanticError>
  struct SemanticErrorBuilder;
}

namespace spp {
  /// A resolved type given to an error in place of a type ast:
  /// named as seen from "In" ("TypeRef::AstIn") and placed at
  /// "At", so an error that points at the type points there.
  /// Held by value, as "ERR_ARGS" builds its arguments before the
  /// error is. Made by "ErrTypeAt".
  SPP_EXP_CLS template <typename R = analyse::scopes::TypeRef>
  struct ErrType {
    R Ref;
    asts::Ast const *At = nullptr;
    analyse::scopes::Scope const *In = nullptr;
  };

  /// "ref" for an error message, named in "in" and placed at "at"
  /// ("ErrType").
  SPP_EXP_FUN template <typename R>
  auto ErrTypeAt(R const &ref, asts::Ast const &at, analyse::scopes::Scope const &in) -> ErrType<R> {
    return {ref, &at, &in};
  }

  /// Build the arguments tuple from the parameter pack, which
  /// will be passed into the semantic error builder.
  SPP_EXP_FUN template <typename... Args>
  auto MakeErrArgs(Args &&... args) -> Tup<Args...> {
    return {std::forward<Args>(args)...};
  }

  namespace detail {
    template <typename T>
    constexpr auto kIsErrType = false;

    template <typename R>
    constexpr auto kIsErrType<ErrType<R>> = true;
  }

  /// Raise an error from a deferred argument binder, and any
  /// sub-errors. Each ast the error quotes is quoted from the file
  /// it was parsed from, so no scope is needed to find it.
  SPP_EXP_FUN template <typename E, typename A> requires std::derived_from<E, analyse::errors::SemanticError>
  SPP_ATTR_COLD SPP_ATTR_NORETURN
  auto Raise(A &&arg_binder, Vec<Str> sub_errors = {}) -> void {
    // A resolved type ("ErrType") is named in the scope it was
    // given, and kept alive for the build.
    auto named = Vec<Shared<void const>>();
    const auto adapt = [&]<typename T>(T &&arg) -> decltype(auto) {
      if constexpr (detail::kIsErrType<std::remove_cvref_t<T>>) {
        auto type = arg.Ref.AstIn(*arg.In);
        SPP_ASSERT(type != nullptr);
        if (arg.At != nullptr) { type = type->WithSourceSpanAt(*arg.At); }
        named.emplace_back(type);
        return static_cast<asts::Ast const&>(*type);
      }
      else { return std::forward<T>(arg); }
    };
    apply(
      [&]<typename... Args2>(Args2 &&... unpacked_args) {
        analyse::errors::SemanticErrorBuilder<E>()
          .WithSubErrors(std::move(sub_errors))
          .WithArgs(adapt(std::forward<Args2>(unpacked_args))...).Raise();
      },
      std::forward<A>(arg_binder)());
    std::unreachable();
  }

  /// Raise an error if a condition is met: a tidier "if (...) {
  /// Raise ... }". The arguments are bound only if it is.
  SPP_EXP_FUN template <typename E, typename A> requires std::derived_from<E, analyse::errors::SemanticError>
  auto RaiseIf(const bool condition, A &&arg_binder) -> void {
    if (condition) { Raise<E>(std::forward<A>(arg_binder)); }
  }
}

SPP_EXP_CLS template <typename T> requires std::derived_from<T, spp::analyse::errors::SemanticError>
struct spp::analyse::errors::SemanticErrorBuilder final :
  spp::utils::errors::AbstractErrorBuilder<T> {
  SPP_ATTR_COLD SemanticErrorBuilder() = default;

  ~SemanticErrorBuilder() override = default;

  /// Store the sub errors into an internal vector and return
  /// this object, allowing for easy chaining.
  auto WithSubErrors(Vec<Str> &&sub_errors) -> SemanticErrorBuilder& {
    _SubErrors = std::move(sub_errors);
    return *this;
  }

  /// The internal master "Raise" method for errors. Everything that
  /// reads an ast is taken now (the asts may not outlive the error):
  /// each block's file, place and span, and the "Instantiated here"
  /// block; the message is rendered only if it is read
  /// ("SemanticError::_Render"), as most raised errors are caught and
  /// dropped (an overload that does not match).
  SPP_ATTR_COLD SPP_ATTR_NORETURN auto Raise() -> void override {
    const auto cast_error = dynamic_cast<SemanticError*>(this->_ErrObj.get());
    _AddInstantiatedFrom(*cast_error);

    // Each block that quotes source (an error and its context) is
    // quoted through the file its ast was parsed from, which its
    // position names ("ErrorFormatter::Owning"). An ast no file
    // holds (generated) is written out instead, and its diagnostic
    // filed under the error's first block from a file, marked as
    // generated, so an editor shows it beside the rest of the error.
    auto unowned = Vec<ErrorInformation*>();
    auto file = Str();
    for (auto &info : cast_error->ErrorInfo) {
      if (info.Kind != ErrorInformationKind::ERROR and info.Kind != ErrorInformationKind::CONTEXT) { continue; }
      info.Formatter = spp::utils::errors::ErrorFormatter::Owning(info.Ast);
      if (info.Formatter == nullptr) {
        info.Quoted = spp::utils::errors::ErrorFormatter::WithoutSource(info.Ast, info.Tag);
        unowned.emplace_back(&info);
        continue;
      }
      info.Start = info.Ast->PosStart();
      info.Size = info.Ast->PosEnd() - info.Ast->PosStart();
      info.Span = info.Formatter->SpanOfAst(info.Ast);
      if (file.empty()) { file = info.Span.File; }
    }
    for (auto *info : unowned) { info->Span = spp::utils::errors::SourceSpan{.File = file}; }
    cast_error->SubErrors = std::move(_SubErrors);
    throw T(*this->_ErrObj);
  }

private:
  /// List of sub-errors (the failed overloads of a call).
  Vec<Str> _SubErrors;

  /// Show where the instantiation the error was raised in was asked for ("InstantiatedFrom"), before the footer,
  /// unless a block already quotes that file (one formatter per file) or no file holds the site.
  static auto _AddInstantiatedFrom(SemanticError &error) -> void {
    using spp::utils::errors::ErrorFormatter;
    auto const *const site = InstantiatedFrom();
    auto const *const site_file = site != nullptr ? ErrorFormatter::Owning(site) : nullptr;
    if (site_file == nullptr) { return; }

    auto footer = error.ErrorInfo.end();
    for (auto it = error.ErrorInfo.begin(); it != error.ErrorInfo.end(); ++it) {
      const auto quotes = it->Ast != nullptr
        and (it->Kind == ErrorInformationKind::ERROR or it->Kind == ErrorInformationKind::CONTEXT);
      if (quotes and ErrorFormatter::Owning(it->Ast) == site_file) { return; }
      if (it->Kind == ErrorInformationKind::FOOTER and footer == error.ErrorInfo.end()) { footer = it; }
    }
    error.ErrorInfo.insert(footer, {.Ast = site, .Kind = ErrorInformationKind::CONTEXT, .Tag = "Instantiated here", .Msg = ""});
  }

};
