---
name: gcc-modules-inline-container-member
description: "Link error `undefined symbol: std::exchange<unsigned long, int>`: a member defined in a module interface that inserts into a Set/Map; define it in the .cpp"
updated: 2026-12-25
---

Every file compiles, then lld reports `undefined symbol: unsigned long std::exchange<unsigned long, int>(...)`, referenced from `ankerl::unordered_dense` code in objects that import a module whose interface has a non-template inline member inserting into a `Set`. The importers treat the helper as the module's, and the module's object has no copy of it. Seen with GCC 17 dev, 2026-12-25 (`body_facts.ixx`, `NodeSet::Mark`), after an unrelated change to the same file.

**Why:** nothing in the error names the module at fault.

**How to apply:** declare the member in the `.ixx` and define it in the module's `.cpp` (`body_facts.cpp`). Look for inline members of a module that the objects named in the error all import.
