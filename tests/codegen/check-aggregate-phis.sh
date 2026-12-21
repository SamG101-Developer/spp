#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of aggregate phis split per field ("codegen::AddAggregatePhiPasses", llvm_pass_aggregate_phis).
# A function or "cor" returning a variant from several places leaves a phi of the whole variant in its caller once
# inlined, which InstCombine does not split. The "case" on it then tests a tag that is constant on every edge, and a
# reference payload goes through ptrtoint/inttoptr. Builds a scratch project at rel with a linear search yielding
# "&U64 or None" ("cor") and one returning "Opt[USize]" ("fun"), each summed by a caller, and asserts:
#   - the program prints the right sums;
#   - neither caller's body in lto.ll has a phi of an aggregate;
#   - the "cor" caller has no ptrtoint or inttoptr, so its pointer stayed a pointer.
# The "Opt[USize]" caller's index check on the returned index stays until LLVM can prove "i < len" at the loop's exit
# (U33 in .triages/upstream-watch.md).
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-aggregate-phis.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

dir="${WORK}/phis"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
use std::console::println
use std::hints::black_box
use std::llvm::no_inline

cor find_ref(xs: &Vec[U64], key: U64) -> GenOnce[&U64 or None] {
  let mut i = 0_uz
  loop i < xs.len() {
    case xs[i]@ == key {
      gen &xs[i]
      ret
    }
    i += 1_uz
  }
  gen None
}

fun find_opt(xs: &Vec[U64], key: U64) -> Opt[USize] {
  let mut i = 0_uz
  loop i < xs.len() {
    case xs[i]@ == key { ret Some(val=i) }
    i += 1_uz
  }
  ret None
}

!no_inline
fun sum_gen(xs: &Vec[U64], keys: &Vec[U64]) -> U64 {
  let mut sum = 0_u64
  let mut k = 0_uz
  loop k < keys.len() {
    let r = find_ref(&xs, keys[k]@)
    sum += case r of {
      is &U64() { r@ }
      else { 0_u64 }
    }
    k += 1_uz
  }
  ret sum
}

!no_inline
fun sum_opt(xs: &Vec[U64], keys: &Vec[U64]) -> U64 {
  let mut sum = 0_u64
  let mut k = 0_uz
  loop k < keys.len() {
    let found = find_opt(&xs, keys[k]@)
    sum += case found of {
      is Some(val as i) { xs[i]@ }
      else { 0_u64 }
    }
    k += 1_uz
  }
  ret sum
}

fun main() -> Void {
  let n = black_box(64_uz)
  let mut xs = Vec[U64]::new()
  let mut keys = Vec[U64]::new()
  let mut i = 0_uz
  loop i < n {
    xs.append(U64::from(i) * 3_u64)
    keys.append(U64::from(i) * 2_u64)
    i += 1_uz
  }
  println("{} {}", sum_gen(&xs, &keys), sum_opt(&xs, &keys))
}
EOF

# The body of the function named "main::<name>$..." in "ll".
fn_ir() {
    local ll="$1" name="$2"
    awk -v f="main::${name}\$" '/^define/ && index($0, f) { p = 1 } p { print } p && /^}/ { p = 0 }' "${ll}"
}

if build_project "aggregate phis [rel]" "${dir}" rel; then
    run_exe "${EXE}" "${dir}/run.log"
    ll="$(dirname "${EXE}")/llvm/lto.ll"
    if [[ ${RC} -ne 0 ]] || ! diff -q <(echo "1386 1386") "${dir}/run.log" > /dev/null; then
        fail "sums: exit ${RC}, expected 0 and \"1386 1386\"" "${dir}/run.log"
    else
        ok "sums"
    fi
    for name in sum_gen sum_opt; do
        body="$(fn_ir "${ll}" "${name}")"
        if [[ -z "${body}" ]]; then
            fail "${name}: not found in lto.ll"
        elif grep -qE '= phi (%|\{|\[)' <<< "${body}"; then
            fail "${name}: phi of an aggregate left: $(grep -m1 -E '= phi (%|\{|\[)' <<< "${body}" | cut -c1-120)"
        else
            ok "${name}: no aggregate phi"
        fi
    done
    if grep -qE 'ptrtoint|inttoptr' <<< "$(fn_ir "${ll}" sum_gen)"; then
        fail "sum_gen: the yielded reference goes through an integer"
    else
        ok "sum_gen: no ptrtoint or inttoptr"
    fi
else
    failures=$((failures + 1))
fi

finish
