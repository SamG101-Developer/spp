#!/usr/bin/env bash
# Install the requested Clang and point CC/CXX at it. Its libstdc++
# is the GCC lane's, from ppa:ubuntu-toolchain-r/ppa: clang picks
# the newest GCC under /usr/lib/gcc by itself.
set -euo pipefail
source .github/scripts/lib/retry.sh

retry sudo "${RUNNER_TEMP}/llvm.sh" "${CLANG_VERSION}"

# Writes the GCC's CC/CXX to GITHUB_ENV; they are replaced below.
bash .github/scripts/setup/install-gcc-linux.sh
gcc_cxx="$(sed -n 's/^CXX=//p' "$GITHUB_ENV" | tail -1)"
gcc_dir="$(dirname "$("$gcc_cxx" -print-libgcc-file-name)")"

# Check clang took it: otherwise it silently picks the image's own,
# older GCC.
for driver in "clang-${CLANG_VERSION}" "clang++-${CLANG_VERSION}"; do
  selected="$("$driver" -v -fsyntax-only -x c /dev/null 2>&1 | sed -n 's/^Selected GCC installation: //p')"
  if [ "$(readlink -f "$selected")" != "$(readlink -f "$gcc_dir")" ]; then
    echo "::error::${driver} selected GCC '${selected}', not ${gcc_dir}" >&2
    exit 1
  fi
done

# And that it builds and runs a C and a C++ program (an exception
# included) with -Werror, as CMake's first check does: a broken link
# fails here rather than inside configure.
probe="$(mktemp -d)"
printf 'int main(void) { return 0; }\n' > "${probe}/c.c"
printf '#include <stdexcept>\nint main() { try { throw std::runtime_error("x"); } catch (...) { return 0; } return 1; }\n' \
  > "${probe}/cxx.cpp"
"clang-${CLANG_VERSION}" -Werror "${probe}/c.c" -o "${probe}/c"
"clang++-${CLANG_VERSION}" -Werror "${probe}/cxx.cpp" -o "${probe}/cxx"
"${probe}/c"
"${probe}/cxx"
rm -rf "$probe"

# CMake's "import std" builds libstdc++'s std module from the json
# the compiler points at.
modules_json="$("clang++-${CLANG_VERSION}" -print-file-name=libstdc++.modules.json)"
if [ ! -f "$modules_json" ]; then
  echo "::error::clang++ cannot find libstdc++.modules.json (got '${modules_json}'), which import std needs" >&2
  exit 1
fi

{
  echo "CC=clang-${CLANG_VERSION}"
  echo "CXX=clang++-${CLANG_VERSION}"
} >> "$GITHUB_ENV"
