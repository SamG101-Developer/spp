---
name: build-tree-records-its-sources
description: "a cached CI build tree holds a manifest of source blob hashes; only files that differ get a new mtime"
updated: 2026-12-24
---

The cached `build` tree carries `build/.source-manifest`: the blob hash of every tracked file of its last good build.
`restore-mtimes` runs after the tree is restored and dates each file that matches as old; the rest keep the checkout's
new mtime, so Ninja rebuilds them. `restore_mtimes.py record` writes it, only after a successful build.

**Why:** files used to be dated by their last commit. A PR falls back to `master`'s tree, and a commit made on the
branch before that tree was built looked older than objects that had never seen it. The fuzz lane then compiled `ast.ixx`
against a stale `ast_kind` module: "no member named 'kOperandRefAst'" (2026-12-24). The failed run saved its tree, so
the next one would have failed alike.

**How to apply:** a CI-only error about a name that plainly exists is a stale tree: look for "N of M tracked files
changed since the build tree was built" in the log. Never record after a failed build. A tree with no manifest is
rebuilt whole, so the first run after this change is slow.
