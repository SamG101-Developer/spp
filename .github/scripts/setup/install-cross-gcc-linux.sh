#!/usr/bin/env bash
# Install a cross gcc and its /usr/<triple> sysroot (args: "aarch64-linux-gnu" [package, if not gcc-<triple>]).
# Package "arm-gnu" is Arm's own release instead, for a target Ubuntu packages no gcc for (aarch64_be): it
# carries its own sysroot, exported as SPP_CI_QEMU_SYSROOT, and its gcc goes on PATH as <triple>-gcc, the
# name spp links with. Package "hexagon" is Qualcomm's clang, lld and musl, as no gcc targets Hexagon Linux, set up
# the same way.
set -euo pipefail
source .github/scripts/lib/retry.sh
source .github/scripts/lib/verified-fetch.sh

if [ "${2:-}" = hexagon ]; then
  root="${RUNNER_TEMP}/hexagon"
  name="clang+llvm-${HEXAGON_VERSION}-cross-hexagon-unknown-linux-musl_x86_64-linux-gnu.tar.zst"
  verified_extract \
    "https://artifacts.codelinaro.org/artifactory/codelinaro-toolchain-for-hexagon/${HEXAGON_VERSION}/${name}" \
    "$HEXAGON_SHA256" "$root" 2
  sysroot="${root}/target/hexagon-unknown-linux-musl"
  ls "${sysroot}/usr/lib/Scrt1.o" "${sysroot}/usr/lib/libunwind.a" > /dev/null

  # gcc links its unwinder by itself, clang does not. Static, so the
  # program needs no library that musl does not come with.
  mkdir -p "${root}/wrap"
  printf '#!/bin/sh\nexec %q "$@" -Wl,-l:libunwind.a\n' \
    "${root}/bin/hexagon-unknown-linux-musl-clang" > "${root}/wrap/$1-gcc"
  chmod +x "${root}/wrap/$1-gcc"

  echo "${root}/wrap" >> "$GITHUB_PATH"
  echo "SPP_CI_QEMU_SYSROOT=${sysroot}" >> "$GITHUB_ENV"
  "${root}/wrap/$1-gcc" --version | head -1
  exit 0
fi

if [ "${2:-}" != arm-gnu ]; then
  # With recommends: the target's libc (crt files, libm) is only a recommendation of its gcc.
  retry sudo apt-get update -qq
  retry sudo apt-get install -y "${2:-gcc-$1}"
  ls "/usr/$1/lib/Scrt1.o" > /dev/null
  exit 0
fi

arm="${1/-linux-/-none-linux-}"
key="ARM_GNU_SHA256_$(tr 'a-z_-' 'A-Z__' <<< "${1%%-*}")"
url="https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain/${ARM_GNU_VERSION}/arm-gnu-toolchain-${ARM_GNU_VERSION}-x86_64-${arm}.tar.xz"
root="${RUNNER_TEMP}/arm-gnu"

verified_extract "$url" "${!key:-}" "$root" 1
mkdir -p "$root/wrap"

printf '#!/bin/sh\nexec %q "$@"\n' "${root}/bin/${arm}-gcc" > "${root}/wrap/$1-gcc"
chmod +x "${root}/wrap/$1-gcc"
sysroot="$("${root}/bin/${arm}-gcc" -print-sysroot)"
ls "$("${root}/bin/${arm}-gcc" -print-file-name=Scrt1.o)" > /dev/null

echo "${root}/wrap" >> "$GITHUB_PATH"
echo "SPP_CI_QEMU_SYSROOT=${sysroot}" >> "$GITHUB_ENV"
"${root}/bin/${arm}-gcc" --version | head -1
