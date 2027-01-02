#!/usr/bin/env bash

# End-to-end check of the "std::dynamic" intrinsics, in dev and rel, through the public calls that use them (the
# intrinsics are std's own, !package): "is_exactly" (the value's vtable compared with "Derived"'s for "dyn Base": an
# exact match only, so a "Label" is no "Widget" and a "Button" no "Label"), "narrow_ref"/"narrow_mut" (through
# "downcast_ref"/"downcast_mut": a hit reads the right object, a miss is "None"), and "narrow_pointer" (through the
# owned "downcast" of "Single", "Rc" and "Arc"). The compiler suite only verifies their IR; this runs them. The dev IR
# is checked for "is_exactly" being one compare, with no call.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-dyn-narrowing.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println
cls Widget {
    !public size: S32
}
sup Widget {
    !public !virtual_method
    fun id(&self) -> S32 { ret 1 }
}
cls Label {
    !public text: S32
}
sup Label ext Widget {
    fun id(&self) -> S32 { ret 2 }
}
cls Button {
    !public clicks: S32
}
sup Button ext Widget {
    fun id(&self) -> S32 { ret 3 }
}
fun is_label(w: &dyn Widget) -> S32 {
    let r = std::dynamic::downcast_ref[Label](w)
    let got = case r of {
        is None() { 0 }
        else { 1 }
    }
    ret got
}
fun is_widget(w: &dyn Widget) -> S32 {
    let r = std::dynamic::downcast_ref[Widget](w)
    let got = case r of {
        is None() { 0 }
        else { 1 }
    }
    ret got
}
fun text_of(w: &dyn Widget) -> S32 {
    let r = std::dynamic::downcast_ref[Label](w)
    let got = case r of {
        is &Label(text, ..) { text }
        else { -1 }
    }
    ret got
}
fun text_of_mut(w: &mut dyn Widget) -> S32 {
    let r = std::dynamic::downcast_mut[Label](w)
    let got = case r of {
        is &mut Label(text, ..) { text }
        else { -1 }
    }
    ret got
}
fun single_text(s: Single[dyn Widget]) -> S32 {
    let r = s.downcast[Label]()
    let got = case r of {
        is Pass(val) { val.read().text }
        is Fail(err) { 0 - err.id() }
    }
    ret got
}
fun rc_text(a: std::rc::rc::Rc[dyn Widget]) -> S32 {
    let r = a.downcast[Label]()
    let got = case r of {
        is Pass(val) { val.text }
        is Fail(err) { 0 - err.id() }
    }
    ret got
}
fun arc_text(a: std::threading::arc::Arc[dyn Widget]) -> S32 {
    let r = a.downcast[Label]()
    let got = case r of {
        is Pass(val) { val.text }
        is Fail(err) { 0 - err.id() }
    }
    ret got
}
fun main() -> Void {
    let l = Label(size=1, text=41)
    let b = Button(size=2, clicks=7)
    let w = Widget(size=3)
    println("{} {} {} {} {}", is_label(&l), is_label(&b), is_label(&w), is_widget(&l), is_widget(&w))
    let mut ml = Label(size=4, text=43)
    let mut mb = Button(size=5, clicks=8)
    println("{} {} {} {}", text_of(&l), text_of(&b), text_of_mut(&mut ml), text_of_mut(&mut mb))
    let s1 = single_text(Single::new(Label(size=6, text=45)))
    let s2 = single_text(Single::new(Button(size=7, clicks=9)))
    let r1 = rc_text(std::rc::rc::Rc::new(Label(size=8, text=47)))
    let r2 = rc_text(std::rc::rc::Rc::new(Button(size=9, clicks=1)))
    let a1 = arc_text(std::threading::arc::Arc::new(Label(size=10, text=49)))
    let a2 = arc_text(std::threading::arc::Arc::new(Button(size=11, clicks=2)))
    println("{} {} {} {} {} {}", s1, s2, r1, r2, a1, a2)
}
SPP

WANT="1 0 0 0 1
41 -1 43 -1
45 -3 47 -3 49 -3"

for mode in dev rel; do
    dir="${WORK}/dyn-narrowing-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "dyn-narrowing [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "${WANT}" ]]; then
        fail "dyn-narrowing [${mode}]: wrong result (exit ${RC})" "${dir}/run.log"
        continue
    fi
    ok "dyn-narrowing [${mode}]"

    # "is_exactly" as lowered: a vtable compare, no call.
    [[ "${mode}" == "dev" ]] || continue
    ll="$(find "${dir}/out" -path '*/dev/llvm/*dynamic.ll' | head -1)"
    if [[ -z "${ll}" ]]; then
        fail "dyn-narrowing [ir]: no dynamic.ll"
        continue
    fi
    body="$(awk '/^define .*is_exactly/ { on = 1 } on { print } on && /^}/ { exit }' "${ll}")"
    if [[ -z "${body}" ]]; then
        fail "dyn-narrowing [ir]: no is_exactly definition" "${ll}"
    elif ! grep -q 'icmp eq ptr' <<< "${body}" || grep -qE '^\s*(%[^ ]+ = )?(tail )?call ' <<< "${body}"; then
        fail "dyn-narrowing [ir]: is_exactly is not a single vtable compare" "${ll}"
    else
        ok "dyn-narrowing [ir]"
    fi
done

finish
