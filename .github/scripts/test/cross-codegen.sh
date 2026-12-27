#!/usr/bin/env bash
# Emit the standard library for one target and check that what
# came out describes that target, rather than the host's object
# under a different folder name. A Linux target is then linked,
# with its cross gcc, against the sppc the STL ships for it;
# where either is missing the link fails and only the object is
# checked, and where it succeeds the executable is checked too.
# Given a qemu arch and sysroot, it must link, and then run;
# given "alpine" (musl), it must link and run in Alpine.
#
# The corpus is a fresh `spp init` project - the STL, which its
# [vcs] section clones, plus an entry point that jumps through
# one of spp's own jump tables.
set -euo pipefail
source .github/scripts/lib/scratch-project.sh
source .github/scripts/lib/target-runner.sh

TRIPLE="$1"
EXPECT_ARCH="$2"
EXPECT_LAYOUT="$3"
CODEGEN_OFF="${4:-}"
QEMU="${5:-}"
SYSROOT="${6:-}"
RUN_IN="${7:-}"

SPP="${PWD}/build/spp"
if ! [ -x "$SPP" ]; then
  echo "::error::spp binary not found at ${SPP}"
  exit 1
fi

# One name for every target: the triple's dashes are not a usable
# module folder, and each target is its own job anyway.
scratch_project "$SPP" cross

# "pick" becomes a masked jump table (codegen's llvm_jump_tables).
# The last value is 3 in its low half: were a 32-bit target to
# check only that half, it would take the "== 3" arm. Nothing is
# formatted, to keep the program small enough to link on m68k.
cat > src/main.spp <<'EOF'
use std::hints::black_box
use std::llvm::no_inline

!no_inline
fun pick(n: U64, x: U64) -> U64 {
  ret case n of {
    == 0_u64 { x + 1_u64 }
    == 1_u64 { x * 3_u64 }
    == 2_u64 { x + 7_u64 }
    == 3_u64 { x * 5_u64 }
    == 4_u64 { x + 11_u64 }
    == 5_u64 { x * 7_u64 }
    else { 1000_u64 }
  }
}

fun main() -> Void {
  let mut sum = pick(black_box(0_u64), black_box(10_u64))
  sum = sum + pick(black_box(3_u64), black_box(10_u64))
  sum = sum + pick(black_box(5_u64), black_box(10_u64))
  sum = sum + pick(black_box(6_u64), black_box(10_u64))
  sum = sum + pick(black_box(4294967299_u64), black_box(10_u64))
  case sum == 2131_u64 { std::console::println("Hello world!") }
  else { std::console::println("wrong jump") }
}
EOF

# Hardening the target's backend cannot emit fails the build, so
# those keys are switched off rather than skipped.
features_off "$CODEGEN_OFF"

echo "::group::spp build --target ${TRIPLE}"
LOG="$("$SPP" build -m rel --target "$TRIPLE" --emit-ir 2>&1 | tr '\r' '\n' || true)"
tail -25 <<< "$LOG"
echo "::endgroup::"

# The out folder is the compiler's spelling of the target, not the
# triple asked for, so it is read off the build rather than restated.
FOLDER="$(sed -n 's/^Built object for \([^:]*\):.*/\1/p' <<< "$LOG")"
if [ -z "$FOLDER" ]; then
  echo "::error::spp build --target ${TRIPLE} did not report an object"
  exit 1
fi
echo "folder: ${FOLDER}"

OUT="out/${FOLDER}/rel"
OBJ="${OUT}/llvm/spp.o"
IR="${OUT}/llvm/lto.ll"

# Published so the workflow's failure artefact does not have to
# restate where the build put its output.
echo "ir=${PWD}/${IR}" >> "${GITHUB_OUTPUT:-/dev/null}"

if ! [ -f "$OBJ" ]; then
  echo "::error::no object emitted for ${TRIPLE} at ${OBJ}"
  exit 1
fi

# `file` reads the ELF header, so this is the arch and endianness
# as the backend wrote them, not as the triple claimed: it catches
# a 64-bit assumption on i686 or a little-endian one on s390x. The
# pattern is a regex because `file` renames machines between
# releases - 5.46 reports i386 where 5.45 reported 80386.
DESC="$(file -b "$OBJ")"
echo "object: ${DESC}"
if ! grep -qiE -- "$EXPECT_ARCH" <<< "$DESC"; then
  echo "::error::${OBJ} is not ${EXPECT_ARCH}: ${DESC}"
  exit 1
fi

# A wrong pointer width or endianness here means every offset was
# computed against the wrong target, which the header check above
# would not catch.
LAYOUT="$(grep -m1 '^target datalayout' "$IR" || true)"
echo "layout: ${LAYOUT}"
if ! grep -q -- "$EXPECT_LAYOUT" <<< "$LAYOUT"; then
  echo "::error::datalayout for ${TRIPLE} does not contain '${EXPECT_LAYOUT}': ${LAYOUT}"
  exit 1
fi

# Linked: the executable is checked as the object was.
EXE="${OUT}/cross"
if grep -q '^Built executable:' <<< "$LOG"; then
  EXE_DESC="$(file -b "$EXE")"
  echo "executable: ${EXE_DESC}"
  if ! grep -qiE -- "$EXPECT_ARCH" <<< "$EXE_DESC"; then
    echo "::error::${EXE} is not ${EXPECT_ARCH}: ${EXE_DESC}"
    exit 1
  fi
elif [ -n "${QEMU}${RUN_IN}" ]; then
  echo "::error::${TRIPLE} was to be run but did not link"
  exit 1
else
  echo "not linked (no cross linker or shipped sppc for ${FOLDER})"
fi

# The IR is written before the tables are made, so it still has the
# switch that becomes one; without it the run proves nothing.
if ! awk '/^define /{p = /pick/} p && /switch i64/{n++} END{exit !n}' "$IR"; then
  echo "::error::pick has no switch to make a jump table from in ${IR}"
  exit 1
fi

# Run: the entry point prints one line, if every jump was right.
read -ra RUN <<< "$(target_runner "$QEMU" "$SYSROOT" "$RUN_IN")"
if [ "${#RUN[@]}" -gt 0 ]; then
  RUN+=("${PWD}/${EXE}")
  STATUS=0
  OUTPUT="$(timeout 120 "${RUN[@]}" 2>&1)" || STATUS=$?
  echo "run: ${OUTPUT} (exit ${STATUS})"
  if [ "$STATUS" -ne 0 ] || [ "$OUTPUT" != "Hello world!" ]; then
    echo "::error::${EXE} under ${RUN[0]} exited ${STATUS}: ${OUTPUT}"
    exit 1
  fi
fi

echo "ok: ${TRIPLE}"
