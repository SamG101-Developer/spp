---
name: clang-cl-cache-keys-name-cl
description: clang-cl's cache keys hold cl's version too; Windows images mid-rollout mix MSVC builds and clang refuses the other's modules
updated: 2026-12-15
---

Both cache keys over built artefacts (the build tree's fingerprint in `compose-cache-key.sh`, the small-libs key from
`compiler-id.sh`) take the compiler banner from `.github/scripts/lib/compiler-banner.sh`. For clang-cl that is clang's
`--version` line plus cl's banner. Clang stamps each module file with the MSVC version it compiled against
(`x86_64-pc-windows-msvc19.52.37032`) and refuses one from another (`-Wmodule-file-config-mismatch`, then "definition
of module 'spp.cli' is not available" and a cascade of undeclared `std`/`Str`). On 2026-12-15 the clang-cl lane
restored a tree a `37032` runner had saved onto image `20261207.648` with `37029`, because clang's own banner
(`clang version 23.1.7`) was the whole key.

**Why:** GitHub rolls Windows images out over days, so two MSVC builds serve one runner label at once; MSVC's own
lanes were already safe because their banner is cl's.

**How to apply:** a key over anything clang-cl built goes through `compiler_banner`, never `clang-cl --version`. A
module config mismatch naming two `msvc19.x` versions is a stale restored tree; the key should now prevent it, and
deleting that lane's `build-v*-<image>-clang-cl-*` caches clears one by hand.
