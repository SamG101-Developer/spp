#!/usr/bin/env bash
# Print a macOS runner's memory and CPU load: "snapshot" once in
# full, "sample" as one compact block. The xcode-27 image runs the
# same tests about 2x slower than macos-26 on the same 3 vCPUs, and
# this shows whether memory compression or another process is why.
# Every line starts "probe:" so it can be grepped out of the gtest
# output it interleaves with.
set -uo pipefail

page_size="$(sysctl -n hw.pagesize 2> /dev/null || echo 16384)"

vm() {  # the vm_stat counters, in MB
  vm_stat 2> /dev/null | awk -v ps="$page_size" -F: '
    /Pages free|Pages occupied by compressor|Pages stored in compressor|Swapouts|Pageouts|Compressions|Decompressions/ {
      gsub(/[ .]/, "", $2); printf "%s=%dMB ", $1, $2 * ps / 1048576
    }'
}

line() { printf 'probe: %s\n' "$*"; }

sample() {
  line "$(date -u +%H:%M:%S) load $(sysctl -n vm.loadavg 2> /dev/null)" \
    "| $(memory_pressure -Q 2> /dev/null | sed -n 's/.*free percentage: //p') free" \
    "| swap $(sysctl -n vm.swapusage 2> /dev/null)"
  line "  $(vm)"
  ps -Ao pcpu=,rss=,comm= -r 2> /dev/null | head -6 \
    | awk '{ printf "probe:   %5.1f%% cpu %6d MB %s\n", $1, $2 / 1024, $3 }'
}

case "${1:-sample}" in
  snapshot)
    line "memory $(( $(sysctl -n hw.memsize 2> /dev/null || echo 0) / 1048576 )) MB," \
      "cpus $(sysctl -n hw.ncpu 2> /dev/null), $(sw_vers -productVersion 2> /dev/null) ($(sw_vers -buildVersion 2> /dev/null))"
    sample
    ;;
  sample) sample ;;
  *) echo "usage: $0 snapshot|sample" >&2; exit 2 ;;
esac
