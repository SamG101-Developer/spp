# Checksum-verified download, shared by every step that pulls an
# artefact off the network. After a version bump the digests no
# longer match: run .github/scripts/maint/refresh-pins.sh.
# shellcheck shell=bash

# macOS ships shasum and no sha256sum. Also used on its own, to
# hand a built binary's digest from one job to the next. Hashes
# stdin: a backslash in the path (Windows RUNNER_TEMP) makes
# sha256sum escape the name and prefix the digest with "\".
sha256_of() {
  if command -v sha256sum > /dev/null 2>&1; then
    sha256sum < "$1" | cut -d ' ' -f 1
  else
    shasum -a 256 < "$1" | cut -d ' ' -f 1
  fi
}

# https_get [curl args...]: curl held to https (redirects too) and
# TLS 1.2, failing on an HTTP error, retrying a dropped connection.
https_get() {
  curl --proto '=https' --proto-redir '=https' --tlsv1.2 \
    --fail --silent --show-error --location \
    --retry 3 --retry-all-errors "$@"
}

# verified_fetch <url> <destination> <expected-sha256>
verified_fetch() {
  local url="$1" dest="$2" want="$3" got

  if [ -z "$want" ]; then
    echo "::error::no sha256 is pinned for ${url}; add one to .github/dependencies.toml"
    return 1
  fi

  https_get --output "$dest" "$url"

  # A mismatch is a security failure, so the file goes rather than
  # being left behind.
  got="$(sha256_of "$dest")"
  if [ "$got" != "$want" ]; then
    rm -f "$dest"
    echo "::error::sha256 mismatch for ${url}"
    echo "  expected ${want}"
    echo "  actual   ${got}"
    return 1
  fi

  echo "verified ${dest##*/} (sha256 ${got})"
}

# verified_extract <url> <sha256> <dest> [strip-components]: fetch, verify and unpack a
# .tar.xz/.tar.bz2/.tar.gz/.tar.zst into <dest>, which starts empty.
verified_extract() {
  local url="$1" want="$2" dest="$3" strip="${4:-0}"
  local archive="${RUNNER_TEMP}/${url##*/}" flag
  # tar cannot sniff the compression on stdin.
  case "$archive" in
    *.tar.xz) flag=--xz ;;
    *.tar.bz2) flag=--bzip2 ;;
    *.tar.gz | *.tgz) flag=--gzip ;;
    *.tar.zst) flag=--zstd ;;
    *)
      echo "::error::no known compression for ${archive##*/}"
      return 1
      ;;
  esac
  [ "${RUNNER_OS:-}" = "Windows" ] && dest="$(cygpath -u "$dest")"

  verified_fetch "$url" "$archive" "$want"
  rm -rf "${dest:?}"
  mkdir -p "$dest"
  # On stdin: GNU tar reads Windows' "D:\..." as a remote "host:path".
  tar -x "$flag" -f - -C "$dest" --strip-components="$strip" < "$archive"
}

# verified_install_bin <url> <sha256> <name> [tar-member]: fetch, verify and put <name> on PATH.
verified_install_bin() {
  local url="$1" want="$2" name="$3" member="${4:-}"
  local bin="$HOME/.tools/bin" download="${RUNNER_TEMP}/${name}.download"

  mkdir -p "$bin"
  verified_fetch "$url" "$download" "$want"
  if [ -n "$member" ]; then
    # On stdin: GNU tar reads Windows' "D:\..." as a remote "host:path".
    tar -xzf - -C "$bin" "$member" < "$download"
    [ "$member" = "$name" ] || mv "${bin}/${member}" "${bin}/${name}"
  else
    mv "$download" "${bin}/${name}"
  fi
  chmod +x "${bin}/${name}"
  # GITHUB_PATH is read by every shell, so Windows wants C:\... rather than Git Bash's /c/....
  if [ "${RUNNER_OS:-}" = "Windows" ]; then cygpath -w "$bin"; else echo "$bin"; fi >> "$GITHUB_PATH"
}
