#!/usr/bin/env bash
# Identify the compiler CXX names by its version banner, for the
# key of a cache holding what it built. A runner label can move
# to a new compiler (windows-2025 went to VS 2026's MSVC), and a
# module library built by the old one does not link against the
# new one: the mangled names differ.
set -euo pipefail
source .github/scripts/lib/compiler-banner.sh

if ! banner="$(compiler_banner)"; then
  echo "compiler-id: no version banner from ${CXX:-c++}" >&2
  exit 1
fi

echo "compiler: ${banner}"
echo "id=$(printf '%s' "$banner" | sha256sum | cut -c1-12)" >> "$GITHUB_OUTPUT"
