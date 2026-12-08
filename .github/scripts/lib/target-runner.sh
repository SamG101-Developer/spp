# shellcheck shell=bash
# target_runner <qemu-arch> <sysroot> <run-in>: print the command
# prefix a target's programs run under here, or nothing when the
# target is not run. qemu-user against the target's sysroot (the
# cross gcc's own, SPP_CI_QEMU_SYSROOT, when it set one), or for
# musl Alpine's image, which mounts the working directory at its
# own path, so a program under it runs by its absolute path.
# SPP_TEST_ONLY, which picks the one test `spp test` re-runs after
# a failure, goes into the container; qemu passes it on itself.
target_runner() {
  local qemu="$1" sysroot="$2" run_in="$3"
  if [ -n "$qemu" ]; then
    echo "qemu-${qemu} -L ${SPP_CI_QEMU_SYSROOT:-/usr/${sysroot}}"
  elif [ "$run_in" = alpine ]; then
    echo "docker run --rm -e SPP_TEST_ONLY -v ${PWD}:${PWD} ${SPP_CI_MUSL_RUN_IMAGE}"
  fi
}
