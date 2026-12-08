#!/usr/bin/env bash
# The two halves of the cached-tool action around its cache step.
#
#   key     publish the tool's install prefix and cache key (the
#           action adds the install script's hash). Keyed on the
#           tool's own [pin.<tool>] values, not the whole manifest,
#           so an unrelated bump leaves it cached; and on the image
#           as well as the arch, since a build links the image's
#           libraries (gdb its libpython). Every key starts with
#           `tool-`: prune-caches.sh sweeps them through that prefix.
#   expose  put the prefix's bin on PATH and check BINARY runs.
set -euo pipefail

case "${1:-}" in
  key)
    name="$(printf '%s' "$TOOL" | tr 'a-z-' 'A-Z_')"
    prefix_var="SPP_CI_${name}_PREFIX"
    prefix="${!prefix_var:-}"
    [ -n "$prefix" ] || { echo "::error::no [prefix] ${TOOL} in .github/dependencies.toml"; exit 1; }

    pins="$(python3 .github/scripts/lib/pins.py env | grep -E "^${name}_(VERSION|COMMIT|TAG|ASSET|SHA256)[_=]" || true)"
    [ -n "$pins" ] || { echo "::error::no [pin.${TOOL}] in .github/dependencies.toml"; exit 1; }
    digest="$(printf '%s\n' "$pins" | sha256sum | cut -c1-12)"

    {
      echo "prefix=${prefix}"
      echo "key=tool-${TOOL}-${ImageOS:-$RUNNER_OS}-${RUNNER_ARCH}-${digest}"
    } >> "$GITHUB_OUTPUT"
    ;;
  expose)
    echo "${TOOL_PREFIX}/bin" >> "$GITHUB_PATH"
    "${TOOL_PREFIX}/bin/${BINARY}" --version | head -1
    ;;
  *)
    echo "usage: cached-tool.sh key|expose" >&2
    exit 1
    ;;
esac
