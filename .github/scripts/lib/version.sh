# Where the release version and its notes live, and what a version looks like.
# shellcheck shell=bash

VERSION_FILE=VERSION
# shellcheck disable=SC2034  # read by the scripts that source this
CHANGELOG_DIR=changelog

# is_semver <text>: MAJOR.MINOR.PATCH, no leading zeros, nothing else.
is_semver() {
  [[ "$1" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]]
}

# newer <a> <b>: true when version a sorts after version b.
newer() {
  [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -n 1)" = "$1" ]
}

# read_version [file]: the file's version with its whitespace gone.
read_version() {
  tr -d '[:space:]' < "${1:-$VERSION_FILE}"
}
