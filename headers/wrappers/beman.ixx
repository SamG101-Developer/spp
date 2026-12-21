module;
#include <beman/expected/expected.hpp>
#include <beman/optional/optional.hpp>

// The standard's guide ([optional.optional.general]), missing from beman.
namespace beman::optional {
  template <class T>
  optional(T) -> optional<T>;
}

/// The beman module provides optional and expected with reference support
/// (P2988 optional<T&>, and expected<T&, E>), which MSVC's STL lacks; see
/// .triages/upstream-watch.md. types.ixx aliases them as Opt and Expected.
export module beman;

export namespace beman::optional {
  using ::beman::optional::optional;
  using ::beman::optional::nullopt_t;
  using ::beman::optional::nullopt;
  using ::beman::optional::in_place_t;
  using ::beman::optional::in_place;
  using ::beman::optional::bad_optional_access;
  using ::beman::optional::make_optional;
  using ::beman::optional::swap;
  using ::beman::optional::operator==;
  using ::beman::optional::operator!=;
  using ::beman::optional::operator<;
  using ::beman::optional::operator>;
  using ::beman::optional::operator<=;
  using ::beman::optional::operator>=;
  using ::beman::optional::operator<=>;
}

export namespace beman::expected {
  using ::beman::expected::expected;
  using ::beman::expected::unexpected;
  using ::beman::expected::unexpect_t;
  using ::beman::expected::unexpect;
  using ::beman::expected::bad_expected_access;
}
