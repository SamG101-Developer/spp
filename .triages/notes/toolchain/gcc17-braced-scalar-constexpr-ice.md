---
name: gcc17-braced-scalar-constexpr-ice
description: "GCC 17 trunk from r17-4199 to before r17-7571 (fixed 2026-12-14) ICEs (verify_ctor_sanity) on a constexpr local braced-initialised as a scalar (T{x}) in a template, even uninstantiated; GCC PR 127395; spell the type: constexpr T c{x}"
updated: 2026-12-26
---

GCC 17 trunk builds from r17-4199 (`dad7275f7cc`, the first PR126811 fix) up to r17-7571 ICE with
`internal compiler error: in verify_ctor_sanity, at cp/constexpr.cc` on a `constexpr` local initialised by a braced
functional cast to a scalar type inside a template:
`template <class T> struct H { std::size_t f() { static constexpr auto c = std::size_t{1}; return c; } };`.
It fires at parse time, so an uninstantiated template in a header is enough. Any standard mode.
GCC 14.2 compiles it, and GCC 16 predates the culprit commit. GCC PR 127395, fixed on trunk
by r17-7571 (`75ba55dfc03`, 2026-12-14), a rework of the PR126811 fix. `/usr/local/gcc-dev` (2026-11-25) predates it and
still ICEs (checked 2026-12-26).
First hit in Neargye/semver's `std::hash<semver::version>` (`semver.hpp:1712`); protobuf, abseil, folly hit it too.

**Why:** a third-party header with this pattern stops every affected GCC trunk build that includes it, and a module
wrapper cannot avoid it, since the GMF still parses the header.

**How to apply:** on this ICE, update GCC trunk to r17-7571 or later. To check a build, compile the one-liner above
with it. If the GCC cannot move, spell the type: `static constexpr std::size_t c{x};` or `= x;`, not
`= std::size_t{x};`.
