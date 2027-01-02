#!/usr/bin/env bash
# Install the pinned GCC from ppa:ubuntu-toolchain-r/ppa and point
# CC/CXX at it. The stable PPA carries releases; its /test sibling
# only ever has trunk snapshots.
set -euo pipefail
source .github/scripts/lib/retry.sh

major="${GCC_VERSION%%.*}"

retry sudo add-apt-repository -y ppa:ubuntu-toolchain-r/ppa
# add-apt-repository succeeds when the PPA's index cannot be fetched, and
# the install below would then take Ubuntu's own, older GCC.
retry sudo apt-get update --error-on=any
retry sudo apt-get install -y "gcc-${major}" "g++-${major}"

cc="/usr/bin/gcc-${major}"
cxx="/usr/bin/g++-${major}"

# The PPA keeps only its newest build, so the pin names a release and
# a PPA that has moved past it fails here.
full="$("$cxx" -dumpfullversion)"
case "${full}." in
  "${GCC_VERSION}".*) ;;
  *)
    echo "::error::ppa:ubuntu-toolchain-r/ppa has GCC ${full}, not the pinned ${GCC_VERSION}" >&2
    exit 1
    ;;
esac

# SPP_STATIC_RUNTIME links these statically (the sanitizer runtimes when sanitized); -print-file-name echoes the bare name when it is missing.
for archive in libstdc++.a libasan.a libubsan.a; do
  if [ "$("$cxx" -print-file-name="$archive")" = "$archive" ]; then
    echo "::error::GCC ${full} has no ${archive}; SPP_STATIC_RUNTIME cannot link" >&2
    exit 1
  fi
done

{
  echo "CC=${cc}"
  echo "CXX=${cxx}"
} >> "$GITHUB_ENV"
