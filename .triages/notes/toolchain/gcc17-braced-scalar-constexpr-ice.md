---
name: gcc17-braced-scalar-constexpr-ice
description: "GCC 17 trunk ICEs (verify_ctor_sanity) on a constexpr local braced-initialised as a scalar (T{x}) in a template, even uninstantiated; GCC PR 127395; spell the type: constexpr T c{x}"
updated: 2026-12-13
---

GCC 17 trunk (since r17-4199, `dad7275f7cc`, the first PR126811 fix) ICEs with `internal compiler error: in
verify_ctor_sanity, at cp/constexpr.cc` on a `constexpr` local initialised by a braced functional cast to a scalar
type inside a template: `template <class T> struct H { std::size_t f() { static constexpr auto c = std::size_t{1};
return c; } };`. It fires at parse time, so an uninstantiated template in a header is enough. Any standard mode.
GCC 14.2 compiles it, and GCC 16 predates the culprit commit. Tracked as GCC PR 127395 ([17 Regression], ASSIGNED; the
fix is tied to a rework of PR126811); as of 2026-12-13 nothing landed, and `/usr/local/gcc-dev` (2026-11-25) has it.
First hit in Neargye/semver's `std::hash<semver::version>` (`semver.hpp:1712`); protobuf, abseil, folly hit it too.

**Why:** a third-party header with this pattern stops every GCC trunk build that includes it, and a module wrapper
cannot avoid it, since the GMF still parses the header.

**How to apply:** in our code, write `static constexpr std::size_t c{x};` or `= x;`, never `= std::size_t{x};` in a
template. In a dependency, patch upstream with that spelling and pin the fixed commit. To check whether trunk is fixed,
compile the one-liner above with the newest `/usr/local/gcc-dev`.
