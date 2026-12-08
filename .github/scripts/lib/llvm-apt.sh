# shellcheck shell=bash
# llvm_apt <major> [package...]: make apt.llvm.org's <major>
# release installable, then install the named packages from it.
# The first call for a major in a job fetches and verifies
# llvm.sh and runs it, which adds the repository and installs
# that release's clang, lld and lldb; a later call only installs
# packages. Every llvm.sh run goes through here.
source .github/scripts/lib/retry.sh
source .github/scripts/lib/verified-fetch.sh

llvm_apt() {
  local major="$1" installer="${RUNNER_TEMP}/llvm.sh"
  local -a lldb_pkgs
  shift
  if ! grep -Eqs "llvm-toolchain-[a-z]+-${major}([^0-9]|\$)" /etc/apt/sources.list.d/*; then
    if [ ! -x "$installer" ]; then
      verified_fetch https://apt.llvm.org/llvm.sh "$installer" "$LLVM_SH_SHA256"
      chmod +x "$installer"
    fi
    # llvm.sh always installs lldb, and every apt.llvm.org lldb
    # ships /etc/lldb/lldbinit with no Replaces:, so one release
    # cannot unpack over another's (a Clang lane's major beside
    # the LLVM libraries' major).
    mapfile -t lldb_pkgs < <(
      dpkg-query -W -f '${db:Status-Abbrev}\t${binary:Package}\n' \
        | awk '$1 ~ /^i/ && $2 ~ /lldb/ { print $2 }'
    )
    if [ ${#lldb_pkgs[@]} -gt 0 ]; then
      sudo apt-get purge -y "${lldb_pkgs[@]}"
    fi
    retry sudo "$installer" "$major"
  fi
  if [ $# -gt 0 ]; then
    retry sudo apt-get install -y "$@"
  fi
}
