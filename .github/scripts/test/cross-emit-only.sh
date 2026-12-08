#!/usr/bin/env bash
# Run cross-codegen.sh for each object-only target in TARGETS,
# one "triple;arch;layout;off" row per line, in turn: every row
# runs, and the failures are listed together at the end. A
# failed target's IR is copied to RUNNER_TEMP/cross-ir, as the
# next target remakes the scratch project it was in.
set -euo pipefail

failed=()
# Read on descriptor 3, so nothing cross-codegen.sh runs can
# consume the remaining rows from stdin.
while IFS=';' read -r -u 3 triple arch layout off; do
  [ -n "$triple" ] || continue
  out="$(mktemp)"
  if ! GITHUB_OUTPUT="$out" bash .github/scripts/test/cross-codegen.sh "$triple" "$arch" "$layout" "$off"; then
    failed+=("$triple")
    ir="$(sed -n 's/^ir=//p' "$out")"
    mkdir -p "${RUNNER_TEMP}/cross-ir"
    if [ -f "$ir" ]; then cp "$ir" "${RUNNER_TEMP}/cross-ir/${triple}.ll"; fi
  fi
done 3<<< "$TARGETS"

if [ "${#failed[@]}" -gt 0 ]; then
  echo "::error::failed: ${failed[*]}"
  exit 1
fi
