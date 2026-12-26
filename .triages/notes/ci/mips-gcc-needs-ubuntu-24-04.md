---
name: mips-gcc-needs-ubuntu-24-04
description: "Ubuntu 26.04 packages no MIPS cross gcc, so the three MIPS cross-codegen rows run on ubuntu-24.04 through the matrix row's `os`"
updated: 2026-12-25
---

`gcc-mips-linux-gnu`, `gcc-mipsel-linux-gnu` and `gcc-mips64el-linux-gnuabi64` are in Ubuntu 22.04 and 24.04 but not
26.04 ("Unable to locate package"). In `_cross_codegen.yaml` those rows set `os: "ubuntu-24.04"`, which `runs-on` takes
over the build's image; the label is `[runner] linux-mips`. sppc builds its MIPS libraries on the same image.

**Why:** the failure looks like an apt blip (it is retried three times), but the packages are gone.
**How to apply:** the spp binary is built on 26.04 and run on 24.04, so it must need no glibc above 2.39 (2.38 on
2026-12-25; `objdump -T spp | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1`). When 24.04 retires, fetch a toolchain as
`arm-gnu` does for aarch64_be, or make the rows object-only.
