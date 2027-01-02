#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that every command says by its exit code whether it worked, as CI and scripts go by nothing else:
# "spp build", "run", "test", "vcs" and "clean", each where it works and for each way it can fail. "spp test" exited 0
# when a dependency could not be fetched, having run no test, and "spp clean" for a target it does not know.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-exit-codes.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

# Run spp in "dir" with the further arguments: it must exit "want" (0, or 1 for a failure), and say "says" if that is
# not empty.
expect() {
    local name="$1" dir="$2" want="$3" says="$4" rc
    shift 4
    (cd "${dir}" && "${SPP}" "$@" > "${WORK}/last.log" 2>&1)
    rc=$?
    if (( rc != want )); then
        fail "${name}: exit ${rc}, not ${want}" "${WORK}/last.log"
    elif [[ -n "${says}" ]] && ! grep -qF -- "${says}" "${WORK}/last.log"; then
        fail "${name}: did not say '${says}'" "${WORK}/last.log"
    else
        ok "${name}"
    fi
}

good="${WORK}/good"
new_project "${good}"
echo 'fun main() -> Void { }' > "${good}/src/main.spp"
mkdir -p "${good}/tst"
cat > "${good}/tst/good.spp" <<'EOF'
!test(group="good")
fun test_passes() -> Void {
    std::console::println("ran the test")
}
EOF

# One that builds no further than its dependencies: "gone" is nowhere to be fetched from.
unfetched="${WORK}/unfetched"
new_project "${unfetched}" "gone = { git = \"file://${WORK}/nowhere\", branch = \"master\" }"
echo 'fun main() -> Void { }' > "${unfetched}/src/main.spp"

broken="${WORK}/broken"
new_project "${broken}"
echo 'fun main() -> Void { let x: Bool = 1_s32 }' > "${broken}/src/main.spp"

empty="${WORK}/empty"
mkdir -p "${empty}"

expect "build" "${good}" 0 "" build
expect "run" "${good}" 0 "" run
expect "test" "${good}" 0 "test(s) passed" test -m dev
expect "vcs" "${good}" 0 "" vcs

for command in build run test vcs; do
    expect "${command}, a dependency that cannot be fetched" "${unfetched}" 1 "" "${command}"
done
for command in build run test; do
    expect "${command}, an error in the code" "${broken}" 1 "" "${command}"
    expect "${command}, an unknown target" "${good}" 1 "bogus" "${command}" -t bogus
done
for command in build run test vcs clean; do
    expect "${command}, no project" "${empty}" 1 "Missing 'src' folder" "${command}"
done
cat > "${good}/tst/good.spp" <<'EOF'
!test(group="good")
fun test_fails() -> Void {
    std::debug::assert(false, "as meant")
}
EOF
expect "test, a test that fails" "${good}" 1 "Failed:" test -m dev
expect "test, no test matches" "${good}" 1 "No unit tests matched" test -m dev -f no_such_test
expect "test, an unknown library" "${good}" 1 "No library named 'nope'" test -l nope

# Before the cleans that work: one that fails removes nothing.
mkdir -p "${good}/out/other-target/dev"
expect "clean, an unknown target" "${good}" 1 "bogus" clean -t bogus
if [[ -d "${good}/out/other-target/dev" ]]; then
    ok "clean, an unknown target: removed nothing"
else
    fail "clean, an unknown target: removed another target's tree"
fi
expect "clean" "${good}" 0 "" clean
if [[ -z "$(ls -A "${good}/out")" ]]; then ok "clean: removed every target"; else fail "clean: left something in out"; fi

finish
