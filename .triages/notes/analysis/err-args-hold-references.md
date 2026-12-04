---
name: err-args-hold-references
description: "ERR_ARGS keeps references to its arguments; an AST made inline in it (WithoutConvention, a fresh InferType) dangles and crashes"
updated: 2026-12-04
---

`ERR_ARGS(...)` is a lambda returning `MakeErrArgs(args...)`, a forwarding `Tup<Args...>` built before the error is:
an lvalue is held by **reference**, an rvalue by value (a `ToString()` string is safe). `*` of a temporary pointer is
an lvalue into an object that dies. So is a view made of a temporary: `StrView("-" + text)` is held by value, but the string it
views dies with the lambda's statement (2026-12-04: the float out-of-bounds error printed its range as garbage).
Pass the `Str` itself, or a view of a named local.
Any argument that is the only owner of a fresh node dies when that lambda returns: `*x->WithoutConvention()`,
`*ref.AstIn(scope)`, and `*x->InferType(sm, meta)` since phase 1 (the default `InferType` builds a fresh copy). The
error then reads freed memory: a test crashed with "killed by signal" and no message (2026-10-08,
`test_invalid_static_method_call_with_an_owned_receiver_of_another_class`).

**How to apply:** build such an AST into a local first, on the error path only (`if (bad) { const auto t = ...;
Raise<E>(..., ERR_ARGS(..., *t)); }`), or pass a resolved type as `ErrTypeAt(ref, node)`, which is held by value.
A node owned elsewhere (a symbol's `FqName()`, a written `Type`) is safe inline. Any call returning a fresh node counts, a local lambda too
(`*p_type()` crashed `test_invalid_comp_arg_type_mismatch` on 2026-12-02), so the scan below also flags `name()` calls.

To find every such site at once (2026-11-24: two in `postfix_expression_operator_runtime_member_access_ast.cpp`, one in
`float_literal_ast.cpp`), scan each `ERR_ARGS(...)` body for `InferType(`, `ToString()` or `AstClone`:

```sh
python3 - <<'PY'
import re, glob
for f in glob.glob('sources/spp/**/*.cpp', recursive=True):
    s = open(f).read()
    for m in re.finditer(r'ERR_ARGS\(', s):
        i, d = m.end(), 1
        while d: d += {'(': 1, ')': -1}.get(s[i], 0); i += 1
        if re.search(r'InferType\(|ToString\(\)|AstClone|\*\w+\(\)|StrView\([^)]*[+(]', s[m.end():i]):
            print(f, s[:m.start()].count('\n') + 1)
PY
```
