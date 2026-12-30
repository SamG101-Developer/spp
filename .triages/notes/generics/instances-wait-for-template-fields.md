---
name: instances-wait-for-template-fields
description: "A class instance never reads its attributes from the template as written: made before the template's fields are resolved, it waits (InstanceStore::AwaitingFields)"
updated: 2026-12-28
---

A class instance's attributes are cloned from the template's and read through the instance's bindings. That is only right
once the template's own attribute types are resolved. Read as written, names are looked up by spelling, and the `m` in
`Arr[Arr[T, m], n]` can be the class's parameter or the asker's argument: `Matrix[T, m, n]`, made inside `sup [T, n, m]
Matrix[T, n, m]`, got its sizes mixed up and gave a false E1 naming one type as both expected and found.

So `FindOrMakeClsInstance` asks the template for its fields first, where it can (`TreeOnRead`). Where it cannot, or they are
being worked out, the instance goes on `InstanceStore::AwaitingFields`; `ReadAwaitingFields` fills it once they are done, or
when something reads one of its attributes. `ClsInstance::Proto` is null until then.

**Why:** it depended on the order classes and `sup` blocks were written in, and stage order hid it in most programs.

**How to apply:** read an attribute's type through `VariableSymbol::TypeRefIn`, which asks for it; reading `Type` directly can
see an instance still waiting. To build a value of a class, use `ClassPrototypeAst::RequireFields`: `QueryFields` returns early
while they are being worked out.
