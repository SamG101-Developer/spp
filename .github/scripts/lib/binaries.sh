# shellcheck shell=bash
# The binaries a build makes, named in one place.

# exe_suffix: ".exe" on a Windows runner, nothing elsewhere.
exe_suffix() {
  if [ "${RUNNER_OS:-}" = "Windows" ]; then
    echo ".exe"
  fi
}

# built_binaries [dir]: spp, then spp_tests when the tree holds
# it; one path per line.
built_binaries() {
  local dir="${1:-build}" exe
  exe="$(exe_suffix)"
  echo "${dir}/spp${exe}"
  if [ -f "${dir}/tests/spp_tests${exe}" ]; then
    echo "${dir}/tests/spp_tests${exe}"
  fi
}
