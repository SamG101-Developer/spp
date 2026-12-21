# shellcheck shell=bash
# compiler_banner [cxx]: the compiler's first version line, for
# a cache key over what it built. clang-cl adds cl's: it
# compiles against MSVC's toolset, and a clang module built
# for one cl version will not load under another, though
# clang's own banner is the same for both. Fails with no
# banner.
compiler_banner() {
  local cxx="${1:-${CXX:-c++}}" banner cl
  command -v "$cxx" > /dev/null || return 1
  case "$(basename "$cxx")" in
    # cl has no --version: run bare, it prints its banner to
    # stderr.
    cl | cl.exe) banner="$("$cxx" 2>&1 > /dev/null | head -1 || true)" ;;
    *) banner="$("$cxx" --version 2>&1 | head -1 || true)" ;;
  esac
  banner="${banner%$'\r'}"

  case "$(basename "$cxx")" in
    clang-cl | clang-cl.exe)
      cl="$(compiler_banner cl)" || return 1
      banner="${banner} / ${cl}"
      ;;
  esac
  [ -n "$banner" ] || return 1
  printf '%s\n' "$banner"
}
