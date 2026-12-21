---
name: comments-wrap-at-80
description: Comments and docstrings wrap at 80 columns; code lines may run to 120
updated: 2026-12-15
---

Comments and docstrings (`///` and `//` in C++, `#` in shell, Python and YAML, Python docstrings) wrap at 80 columns,
counting the indentation and the comment marker. Code lines keep the 120 limit (`line-length = 120` in
`pyproject.toml`). Older files have comments wrapped at 120 (much of `parser_spp.cpp`, `parser_spp.ixx`); match 80 in
anything new, and rewrap an old comment only when editing it anyway.

**Why:** the maintainer's correction (2026-12-15): comment width is 80, not 120.

**How to apply:** wrap every new or rewritten comment at 80 columns, even when the code around it runs longer.
