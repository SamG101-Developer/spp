#!/usr/bin/env bash
# Drive the gtest suite through gtest-parallel, writing
# one log per test.
set -euo pipefail
source .github/scripts/lib/binaries.sh

# The build step guarantees this, but a missing binary reads
# far better here than as every test failing.
binary="${PWD}/build/tests/spp_tests$(exe_suffix)"
if ! [ -x "$binary" ]; then
  echo "::error::test binary not found at $binary"
  exit 1
fi

# The fetch step is skipped on a cache hit alone, so an entry
# saved from a half-finished checkout leaves the directory in
# place with the script missing.
runner="${RUNNER_TEMP}/gtest-parallel/gtest-parallel"
if ! [ -f "$runner" ]; then
  echo "::error::gtest-parallel not found at $runner; the cache entry for GTEST_PARALLEL_COMMIT is incomplete."
  echo "::error::Delete it from the repository's Actions caches, or move the pin in .github/dependencies.toml."
  exit 1
fi

# Resolved before the cd below, so the logs stay where the
# upload steps expect them: tests/gtest-parallel-logs, as a
# local tests/compiler/run.sh leaves them.
log_dir="${PWD}/tests"
probe="${PWD}/.github/scripts/test/macos-load-probe.sh"

# The tests read and write their fixture relative to the cwd,
# as tests/compiler/run.sh does.
work_dir="${PWD}/tests/test_outputs"
mkdir -p "$work_dir"
cd "$work_dir"

# One process per test at cpu_count() workers, so wall-clock
# tracks physical cores and an SMT runner offers twice as many
# logical ones as it can really run.
cpus="$(python3 -c 'import multiprocessing; print(multiprocessing.cpu_count())')"

# A probe that cannot report is not worth failing the sweep for.
cores="?"
model=""
case "$RUNNER_OS" in
  Linux)
    cores="$(lscpu -p=core 2> /dev/null | awk '!/^#/ && !seen[$0]++ { n++ } END { print n + 0 }')" || cores="?"
    model="$(lscpu 2> /dev/null | sed -n 's/^Model name: *//p')" || model=""
    ;;
  macOS)
    cores="$(sysctl -n hw.physicalcpu 2> /dev/null)" || cores="?"
    model="$(sysctl -n machdep.cpu.brand_string 2> /dev/null)" || model=""
    ;;
esac
# macOS runs 2 of its 3: at 3, each compile's memory is
# compressed and decompressed nonstop (~190 MB/s on xcode-27, no
# swap), and every test takes twice as long.
workers="$cpus"
[ "$RUNNER_OS" = "macOS" ] && [ "$cpus" -gt 2 ] && workers=2
echo "cpu: ${cpus} logical, ${cores} physical (${model:-unknown model}); workers ${workers}"

# gtest-parallel strides its enumeration rather than splitting by
# name, so the shards balance themselves and need no filter kept
# in step with the suite.
shard_count="${SHARD_COUNT:-1}"
shard_index="${SHARD_INDEX:-0}"
shard_flags=""
if [ "$shard_count" -gt 1 ]; then
  shard_flags="--shard_count=${shard_count} --shard_index=${shard_index}"
  echo "shard: ${shard_index} of ${shard_count}"
fi

# A binary that dies before main fails every test identically
# and says nothing; on macOS, have lldb print where.
if [ "$RUNNER_OS" = "macOS" ] && ! "$binary" --gtest_list_tests > /dev/null; then
  echo "::error::$binary crashed while listing its tests"
  otool -L "$binary" || true
  # Exported libc++ symbols, and which image each binding lands in.
  nm -m "$binary" | grep -m5 basic_stringstream || true
  DYLD_PRINT_BINDINGS=1 "$binary" --gtest_list_tests 2>&1 | grep -m20 -E 'locale|stringstream' || true
  xcrun lldb --batch -o run -k bt -k quit -- "$binary" --gtest_list_tests || true
  exit 1
fi

# Seed the fixture serially, so the [vcs] clone happens once
# where git is the only thing that can fail, rather than inside
# whichever worker reaches it first.
"$binary" --gtest_filter=SppBootstrap.Fixture

# A lane may run only some suites (the sanitizer lane, whose build is too slow for all of them).
# Not GTEST_FILTER: gtest reads that from the environment, and an empty one matches no tests.
filter_flags=()
if [ -n "${SPP_CI_GTEST_FILTER:-}" ]; then
  filter_flags=("--gtest_filter=${SPP_CI_GTEST_FILTER}")
  echo "filter: ${SPP_CI_GTEST_FILTER}"
fi

# macOS: memory and CPU load before and every 5 minutes during the
# run, straight into the log so a timed-out cell keeps it.
probe_pid=""
if [ "$RUNNER_OS" = "macOS" ]; then
  bash "$probe" snapshot || true
  # The sleep is waited on, so a TERM ends it too rather than
  # leaving it holding the log open.
  (
    trap 'kill "$nap" 2> /dev/null; exit 0' TERM
    while :; do
      sleep 300 &
      nap=$!
      wait "$nap"
      bash "$probe" sample || true
    done
  ) &
  probe_pid=$!
fi

status=0
# shellcheck disable=SC2086
python3 "$runner" \
  "$binary" \
  --output_dir="$log_dir" \
  --workers="$workers" \
  ${filter_flags[@]+"${filter_flags[@]}"} \
  $shard_flags || status=$?

if [ -n "$probe_pid" ]; then
  kill "$probe_pid" 2> /dev/null || true
  bash "$probe" sample || true
fi

# An empty vcs/ passes the compiler's structure validation, so
# on its own it surfaces only as every std symbol being
# undefined in every test.
if [ -z "$(find vcs -name '*.spp' -print -quit 2>/dev/null)" ]; then
  echo "::error::no .spp modules under ${work_dir}/vcs; the [vcs] clone did not land, so every std symbol was undefined"
  exit 1
fi

# Counted from the log directories: a crash leaves a log in failed/ but no FAILED line.
# gtest-parallel nests its passed/, failed/ and interrupted/ under gtest-parallel-logs/.
results_dir="${log_dir}/gtest-parallel-logs"
count() { find "${results_dir}/$1" -name '*.log' 2> /dev/null | wc -l | tr -d ' '; }
{
  heading="### gtest · ${SPP_TEST_MODE:-rel}"
  [ "$shard_count" -gt 1 ] && heading+=" · shard $((shard_index + 1)) of ${shard_count}"
  echo "$heading"
  echo
  echo "passed $(count passed), failed $(count failed), interrupted $(count interrupted)"
  if [ "$(count failed)" -gt 0 ]; then
    echo
    echo '<details><summary>failed tests</summary>'
    echo
    find "${results_dir}/failed" -name '*.log' | sed 's|.*/[^-]*-||; s|-[0-9]*\.log$||' | sort | head -200 | sed 's/^/- /'
    echo
    echo '</details>'
  fi
} >> "${GITHUB_STEP_SUMMARY:-/dev/null}"

# gtest-parallel exits 0 when it finds nothing to run.
if [ "$(( $(count passed) + $(count failed) + $(count interrupted) ))" -eq 0 ]; then
  echo "::error::no tests ran in this shard; check the filter and the binary's --gtest_list_tests output"
  exit 1
fi

exit "$status"
