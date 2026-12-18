#!/usr/bin/env bash
# Fuzz every target the SPP_FUZZ build lists, for FUZZ_SECONDS
# each, from the corpus in fuzz-work/<target>/corpus. With
# FUZZ_SAVE, minimise each corpus for the next run. Crash,
# timeout and oom inputs are copied to fuzz-findings/ for
# upload; any finding fails the script, after every target.
set -euo pipefail

[[ "${FUZZ_SECONDS:-}" =~ ^[1-9][0-9]*$ ]] || { echo "::error::bad FUZZ_SECONDS '${FUZZ_SECONDS:-}'"; exit 1; }
[[ "${FUZZ_SAVE:-}" =~ ^(true|false)$ ]] || { echo "::error::bad FUZZ_SAVE '${FUZZ_SAVE:-}'"; exit 1; }

work="${PWD}/fuzz-work"
findings="${PWD}/fuzz-findings"
mkdir -p "$work" "$findings"

# The list CMake writes, not a glob: a restored build tree can
# still hold the binary of a target since removed.
list="build/tests/fuzz/targets.txt"
if [ ! -f "$list" ]; then
  echo "::error::no ${list}; was the build configured with SPP_FUZZ?"
  exit 1
fi
mapfile -t targets < "$list"

shopt -s nullglob
status=0
for target in "${targets[@]}"; do
  binary="build/tests/fuzz/spp_fuzz_${target}"
  if [ ! -x "$binary" ]; then
    echo "::error::${binary} was not built"
    status=1
    continue
  fi
  echo "::group::${target}"
  bash tests/fuzz/run.sh build "$target" "$work" -max_total_time="$FUZZ_SECONDS" -print_final_stats=1 || status=1

  for finding in "$work/$target/crashes"/*; do
    cp "$finding" "$findings/${target}-${finding##*/}"
    echo "::error::fuzz target ${target} found ${finding##*/}; the input is in the fuzz-findings artifact"
    status=1
  done

  # A failed merge keeps the corpus as it was.
  if [ "$FUZZ_SAVE" = true ]; then
    rm -rf "$work/$target/merged"
    mkdir -p "$work/$target/merged"
    if "$binary" -merge=1 "$work/$target/merged" "$work/$target/corpus" > "$work/$target/merge.log" 2>&1; then
      rm -rf "$work/$target/corpus"
      mv "$work/$target/merged" "$work/$target/corpus"
    else
      echo "::warning::could not minimise the ${target} corpus; saving it unminimised"
    fi
    echo "${target} corpus: $(find "$work/$target/corpus" -type f | wc -l) inputs"
  fi
  echo "::endgroup::"
done
exit "$status"
