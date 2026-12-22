#!/usr/bin/env bash
# platforms: linux macos

# End-to-end check that every function and constant gets a symbol of its own,
# with no help from LLVM: given a name already taken, LLVM renames the second
# (".1"), which keeps calls working (each holds its callee) but leaves two
# functions that a backtrace, a debugger or the linker cannot tell apart. A
# program of two modules with each shape that once mangled alike: methods of
# one signature on different types, in this module and another; static
# methods of one name in blocks over two instances of one type; overloads
# differing only in their return; a generic method; a variadic function
# instantiated over different packs; constants of one name in blocks over
# different types and over two instances of one type; comp generic
# functions, two binding one value written alike at two variant types; and a
# generic bound to a function named "h", whose "$h" mock puts a "$h" in the
# readable name. Asserts:
#   - no function or constant in any module's IR was renamed (".N");
#   - a method's symbol names its type ("main::A::h", "other::B::h");
#   - a debug-info name drops only the hash: the last "$h", not the mock's;
#   - the program prints what each call returns.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-symbol-names.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

project="${WORK}/symnames"
new_project "${project}"
cat > "${project}/src/other.spp" <<'SPP'
!public
cls A { !public x: S32 }
sup A {
  !public
  fun h() -> S32 { ret 3_s32 }
}

!public
cls B { !public x: S32 }
sup B {
  !public
  fun h() -> S32 { ret 4_s32 }
}
SPP
cat > "${project}/src/main.spp" <<'SPP'
cls A { !public x: S32 }
sup A {
  !public
  fun h() -> S32 { ret 1_s32 }
  !public
  cmp t: [S32; 2_uz] = [1_s32, 2_s32]
}

cls B { !public x: S32 }
sup B {
  !public
  fun h() -> S32 { ret 2_s32 }
}

cls W[T] { !public t: T }
sup [T] W[T] {
  !public
  fun get(&self) -> S32 { ret 7_s32 }
}
sup W[Bool] {
  !public
  cmp t: [S32; 2_uz] = [5_s32, 6_s32]
  !public
  fun s() -> S32 { ret 9_s32 }
}
sup W[S32] {
  !public
  cmp t: [S32; 2_uz] = [3_s32, 4_s32]
  !public
  fun s() -> S32 { ret 10_s32 }
}

fun k() -> S32 { ret 8_s32 }
fun k() -> Bool { ret true }

fun f[cmp n: USize]() -> USize { ret n }

fun count[..Ts](..ts: Ts) -> USize { ret 0_uz }

fun pick[F](f: F) -> USize { ret 0_uz }

fun vf[cmp n: Bool or S32]() -> Bool or S32 { ret n }
fun vg[cmp n: Bool or U8]() -> Bool or U8 { ret n }

fun main() -> Void {
  let a: S32 = k()
  let b: Bool = k()
  let w = W[S32](t=0_s32)
  let has = A::t.contains(&2_s32) and W[Bool]::t.contains(&6_s32) and W[S32]::t.contains(&4_s32)
  std::console::println("{} {} {} {}", A::h(), B::h(), other::A::h(), other::B::h())
  std::console::println("{} {} {} {} {} {}", a, b, w.get(), f[1_uz](), f[2_uz](), has)
  std::console::println("{} {} {}", count(1_s32), count(1_s32, true), pick(B::h))
  std::console::println("{} {}", W[Bool]::s(), W[S32]::s())
  case vf[true]() of {
    is Bool(..) { std::console::println("vf bool") }
    else { std::console::println("vf other") }
  }
  case vg[true]() of {
    is Bool(..) { std::console::println("vg bool") }
    else { std::console::println("vg other") }
  }
}
SPP

if build_project "symbol names" "${project}" dev; then
    ir=("$(dirname "${OBJ}")")
    # A function-as-value thunk ends ".as_value.<8 hex>", all digits at times.
    renamed="$(find "${ir[@]}" -name '*.ll' ! -name lto.ll -exec cat {} + \
        | grep -o -E '^(define [^@]*|declare [^@]*|)@"[^"]*::[^"]*\.[0-9]+"' \
        | grep -v -F '.as_value.' | sort -u)"
    if [[ -n "${renamed}" ]]; then
        fail "symbols renamed apart by LLVM: ${renamed//$'\n'/ | }" "${project}/build.log"
    else
        ok "no function or constant renamed apart (\".N\")"
    fi

    defined="$(find "${ir[@]}" -name '*.ll' ! -name lto.ll -exec cat {} + | grep -o -E '^define [^@]*@"[^"]*"')"
    missing=()
    for want in main::A::h main::B::h other::A::h other::B::h 'main::W::get\[T='; do
        grep -q -E "@\"${want}" <<< "${defined}" || missing+=("${want}")
    done
    if (( ${#missing[@]} > 0 )); then
        fail "methods without their type in their symbol: ${missing[*]}" "${project}/build.log"
    else
        ok "each method's symbol names its type"
    fi

    di_name="DISubprogram(name: \"main::pick[F=\$h]\""
    if find "${ir[@]}" -name '*.ll' ! -name lto.ll -exec cat {} + | grep -F "${di_name}" > /dev/null; then
        ok "a debug-info name keeps the \"\$h\" of a function's mock"
    else
        fail "no debug-info name \"main::pick[F=\$h]\" (cut at the wrong \"\$h\")" "${project}/build.log"
    fi

    run_exe "${EXE}" "${project}/run.log"
    rc="${RC}"
    expected=$'1 2 3 4\n8 true 7 1 2 true\n0 0 0\n9 10\nvf bool\nvg bool'
    if (( rc != 0 )); then
        fail "run: exit ${rc}" "${project}/run.log"
    elif [[ "$(cat "${project}/run.log")" != "${expected}" ]]; then
        fail "run printed: $(tr '\n' '|' < "${project}/run.log")" "${project}/run.log"
    else
        ok "each call reaches its own function"
    fi
else
    failures=$((failures + 1))
fi

finish
