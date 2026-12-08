#!/usr/bin/env bash
# Install the requested GCC from Homebrew, which the Linux images
# carry already (installed, but off PATH), and point CC/CXX at it.
#
# ppa:ubuntu-toolchain-r/test is not used for GCC any more: it only
# ever publishes dated trunk snapshots, and the newest gcc-16 it has
# is from March 2026, months before the modules fix in PR125768 that
# this project needs. Homebrew carries releases.
set -euo pipefail
source .github/scripts/lib/retry.sh

major="${GCC_VERSION%%.*}"

brew_bin=/home/linuxbrew/.linuxbrew/bin/brew
[ -x "$brew_bin" ] || brew_bin="$(command -v brew || true)"
if [ -z "$brew_bin" ]; then
  echo "::error::no homebrew on this runner to install GCC ${GCC_VERSION} from" >&2
  exit 1
fi

eval "$("$brew_bin" shellenv)"
export HOMEBREW_NO_ENV_HINTS=1
export HOMEBREW_NO_INSTALL_CLEANUP=1
retry brew update --quiet

# The newest major is plain "gcc"; the ones behind it keep a "gcc@N".
formula="gcc@${major}"
brew info --formula "$formula" > /dev/null 2>&1 || formula="gcc"

# Homebrew's binutils comes in as a dependency but is not used: GCC
# runs the image's "as" and "ld" from PATH (2.46 on 26.04 knows the
# ".base64" directive that 24.04's 2.42 rejected).
retry brew install --quiet "$formula"

prefix="$(brew --prefix "$formula")"
cc="${prefix}/bin/gcc-${major}"
cxx="${prefix}/bin/g++-${major}"
if [ ! -x "$cc" ] || [ ! -x "$cxx" ]; then
  echo "::error::homebrew ${formula} installed no gcc-${major}/g++-${major} under ${prefix}/bin" >&2
  exit 1
fi

# One version per formula, so a pin Homebrew cannot serve has to fail
# here rather than quietly build with whatever it does have.
full="$("$cxx" -dumpfullversion)"
case "${full}." in
  "${GCC_VERSION}".*) ;;
  *)
    echo "::error::homebrew ${formula} is GCC ${full}, not the pinned ${GCC_VERSION}" >&2
    exit 1
    ;;
esac

# SPP_STATIC_RUNTIME links these statically (the sanitizer runtimes when sanitized); -print-file-name echoes the bare name when it is missing.
for archive in libstdc++.a libasan.a libubsan.a; do
  if [ "$("$cxx" -print-file-name="$archive")" = "$archive" ]; then
    echo "::error::homebrew ${formula} ships no ${archive}; SPP_STATIC_RUNTIME cannot link" >&2
    exit 1
  fi
done

# Homebrew's specs file appends "--dynamic-linker <brew>/lib/ld.so" and
# "-rpath <brew>/lib" to every link, which ties the binaries to this
# runner's Homebrew. Drop both (and the blank line after each, as gcc
# rejects a run of them); the header and -L additions stay.
specs="$(dirname "$("$cxx" -print-libgcc-file-name)")/specs"
if [ -f "$specs" ]; then
  awk '
    gap && /^$/ { gap = 0; next }
    { gap = 0 }
    held != "" {
      h = held; held = ""
      if ((h == "*link:" && /^\+ --dynamic-linker /) || (h == "*homebrew_rpath:" && /^-rpath /)) { gap = 1; next }
      print h
    }
    $0 == "*link:" || $0 == "*homebrew_rpath:" { held = $0; next }
    { gsub(/ %\(homebrew_rpath\) /, " "); print }
  ' "$specs" > "${specs}.spp" && mv "${specs}.spp" "$specs"
  if grep -q -e '--dynamic-linker /home/linuxbrew' -e '^-rpath ' -e 'homebrew_rpath' "$specs"; then
    echo "::error::could not strip the Homebrew rpath/loader from ${specs}" >&2
    exit 1
  fi
fi

{
  echo "CC=${cc}"
  echo "CXX=${cxx}"
} >> "$GITHUB_ENV"
