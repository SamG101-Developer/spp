---
name: spp-symbol-mangling
description: "Function symbols are \"path::Owner::name[gns]$h<fnv64>\", constants \"path::<sup header>::name\"; a name taken twice is an ICE, not LLVM's .1 rename; closures \"<enclosing>::{closure#N}$h...\""
updated: 2026-12-22
---

`MangleFnName` (`codegen/llvm_mangle.cpp`) returns a readable part, then `$h` and 16 hex digits of FNV-1a over an
identity string. The readable part is the module path (`MangleModName`: named ancestor scopes joined with `::`, block
scopes like `<sup#...>` dropped), the type a method is written over (its last name: `main::A::h`, `main::W::get`), the
name, and the bound generics short-form (`[T=S32]`, a pack as `[Ts=[A, B]]`). The identity adds the owner's whole
mangled type, the type its block extends, the generics by identity, and the return and parameter types with their
conventions (a type's symbol holds none, so `f(a: &A)` and `f(a: &mut A)` hashed alike until 2026-12-21). The hash is
what keeps overloads apart: s++ overloads on the return type, so the readable part alone is not unique. The owner is
the nearest `sup` around the function that is not its `sup $f ext FunXxx` mock (`EnclosingSup`); every function, free
ones too, sits in such a mock. `MangleClosureName(enclosing, N)` nests `::{closure#N}` and keeps the enclosing hash.

Constants (`MangleCmpName`) are the path, the enclosing block's header as written (`<sup [T: Hash, cmp n: USize]
std::array::Arr[T=T, n=n] ext Hash>`, so all instantiations of one block share one global and two differing blocks over
one type stay apart), and the name. A constant read in a scope with bindings (a comp generic parameter's pre-codegen
placeholder, one per instantiation) also gets the bound generics and a hash, which holds its type too: `f[cmp n: Bool or
S32]` and `g[cmp n: Bool or U8]` both bind `n=true`, and shared one global until 2026-12-22 (the second read the first's
storage). Two kinds share a global of one name rather than raise: placeholders (the value and type are among the
bindings and the hash) and function mocks (zero `{ptr, ptr}`, one per `sup` block an overload is written in). Headers
are not unique: `sup A { fun f }` twice is legal.

Comp keys in names hold no counter or address: a parameter is `C<module>.<name>` (`MangleModName` drops function and
`sup` scopes, so `f[cmp n]` and `g[cmp n]` share `Cmain.n`; the rest of the identity keeps them apart), a member
constant `M<type>.<name>`. The identity part has no `?` fallback: those paths are ICEs. The readable part can still
be empty for a binding whose symbol is not found (`MangleBoundGns` writes `[T=]`); the hash keeps it apart.

`FunctionPrototypeAst` and `CmpStatementAst` raise an ICE when the name is already in the module. LLVM would rename
the second `.1`, which hid real collisions until 2026-12-21: methods of one signature on different types, return-type
overloads each making their own mock class and constant (a pointer-comparing guard), variadic instances over
different packs (`BoundGns` skipped pack bindings), and comp generic placeholders. `tests/codegen/check-
symbol-names.sh` asserts no `.N` symbol in any module's IR.

Three places cut the hash off a mangled name: `MangleClosureName`, the debug-info name in `codegen/llvm_debug.cpp`, and
sppc's `_sppc_bt_put_symbol` (a trailing `$h` + 16 hex digits). Each must cut at the last `$h`: the readable part names
a function's mock as `$<name>`, so `pick(B::h)` is `main::pick[F=$h]`. `MangleTypeName` (LLVM struct names, vtable and
CFI names) reads comp arguments with no value written through the new comp keys (`C<module>.<name>`, `M<MangleTypeId>`,
were `C<id>`, `M<id>`), so those names changed too. Closure types (`$closure$N`) are still named off the process-wide
`Uid()` counter, so a symbol involving one depends on how much was analysed first.

**Why:** symbols are what backtraces, debuggers and the linker see, and LLVM's silent renaming made collisions
invisible.

**How to apply:** a new kind of symbol goes through the mangler and the existing-name check; run
`tests/codegen/run.sh <spp> symbol-names` after touching naming. Related: [[sppc-sibling-repo]],
[[mangled-names-may-change]].
