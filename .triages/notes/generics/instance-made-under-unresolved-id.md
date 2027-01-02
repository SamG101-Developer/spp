---
name: instance-made-under-unresolved-id
description: "An instance made under an unresolved id can never be found (FindTypeSymbolById); with a blanket sup that recursed to E109. Reading a constant through an instance makes that instance first (FindCompMemberId)"
updated: 2026-12-28
---

`Scope::FindTypeSymbolById` answers nothing for an id with `HasUnresolved`. An id is unresolved while one of its comp
arguments reads a constant through an instance not made yet (`Other[n=Wrap[3_uz]::same]` before `Wrap[3_uz]`
exists: `FindCompMemberId` needs the owner instance). `MakeFromId` analysed the arguments (which does not make the
owner) and made `Other[...]` under that unresolved id, so every later request for it made it again. Harmless until a
blanket sup (`sup [T: C] T ext I`, as SPP-STL's `serial/archive.spp` has three of): attaching sups to the new
instance binds `T` to it, which asks for it again, and the cycle `FindOrMakeClsInstance -> AttachSpecificSuperScopes ->
UnifyTypeIds -> BindType -> TypeRef::FindOrMake -> MakeFromId` ran to the class depth limit (E109). Found 2026-12-08
when SPP-STL #152 landed: four gtests reading a sup constant in a type argument failed on every CI lane.

Fixed where the constant is read: `comp_generics::FindCompMemberId` finds or makes the owner (`TypeRef::FindOrMake`), so an
id is unresolved only before values can be read, or while the constant is being read. Until M.7 (2026-12-28) two patches
hid it instead: `MakeFromId` made the owners and keyed again, and a type name with such an argument was resolved a second
time (`TypeIdentifierAst::_Provisional`). Tests: `test_valid_sup_constant_read_in_a_type_argument_beside_a_blanket_sup`,
`test_invalid_sup_constant_read_in_its_declaring_block`.

**Why:** an identity is how an instance is found again; one made under an identity nothing resolves is a fresh
instance per request, and anything that re-requests while making it (sup attachment) loops.

**How to apply:** an E109 whose backtrace repeats `FindOrMakeClsInstance -> AttachSpecificSuperScopes -> ... ->
MakeFromId` with the same id is an unfindable instance, not real polymorphic recursion: check `HasUnresolved` on that
id (a temporary trace of `type_part.ToString()` and the id in `FindOrMakeClsInstance` shows it).
