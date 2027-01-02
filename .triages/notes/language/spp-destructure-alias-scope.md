---
name: spp-destructure-alias-scope
description: "`x as y` is only legal inside an object destructure; the grammar has a split single-identifier rule to enforce it"
updated: 2027-01-02
---

`LocalVariableSingleIdentifierAst::Alias` means "the name written is the *attribute's*, the alias is the binding" -
`BoundName()` (and `BoundNames()`, for any pattern, at any depth) is the name declared, `ExtractName()` the attribute
it is matched by. Use the former for symbols and for "no two alike"; reading `ExtractName` there crashed
`let Q(x as a): Q` and refused two aliases of one attribute. Only an **object**
destructure has an attribute name to rename. A tuple or array destructure binds by position, and a plain `let` or a
function parameter binds the name it was given, so `let x as y = 5`, `fun f(p as q: T)` and `let (a as b) = t` name an
attribute that does not exist.

The grammar used to allow it everywhere, because one rule carried the optional `as` and every context shared it -
which showed up as `fun hello(p` reporting `Expected ':', '::', 'as'`.

**How it is split** (`parser_spp.cpp`): `ParseLocalVariableSingleIdentifier` has no alias;
`ParseLocalVariableSingleIdentifierAliasable` calls it and attaches the optional `as` afterwards
(`p1->Alias = std::move(p2)`, the shape `ParseGlobalUseStatement` already uses for annotations). Only
`ParseLocalVariableNestedForDestructureObject` calls the aliasable one. The same split exists on the case side:
`ParseCaseExpressionPatternVariantSingleIdentifierAliasable`, used only by
`ParseCaseExpressionPatternNestedForDestructureObject`. Writing it as a wrapper rather than duplicating the
rule body matters on the case side, where the plain rule is itself two convention variants.

**Real users of the alias**, all object destructures - `single.spp` (`is Pass[NonNull[T]](val as p)`), `option.spp`
(`is Some[T](val as val1)`), and `tests/compiler/test_parse.cpp` (`let MyType(attr as a) = object`) plus
`test_ast_case_pattern_variant_destructure_object.cpp`. Verified after the split: `std` still builds and runs, the
object forms parse, and the four invalid forms are rejected.

**An error names the whole operator, deliberately.** The maintainer chose that on 2026-09-07 ("go back to allowing ::
after : in the error"), when `::` was two tokens. Since the lexer rework (2026-12-31) an operator is one token, so it
can no longer be expected halfway through.

Note `TokenTypeForMessage` in `parser_error_builder.ixx` must stay in the *named* `spp::parse::errors` namespace, not
an anonymous one: `SyntacticErrorBuilder::Raise` is an exported template, and gcc rejects a module exposing a TU-local
entity ("exposes TU-local entity").
