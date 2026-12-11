### Fixed — a call through an ES import of an outside package no longer binds to an in-repo namesake

`import path from "node:path"; path.resolve( x )` was drawn to every in-repo function named `resolve` (a split, or a
lone confident `via="name"` caller row), and `import { expect } from "vitest"` bound every `expect( … )` in a test
suite to the one in-repo `expect` when a directory of the tree was also called `vitest`. Two changes:

- A default or named ES import whose module the import binder proves is outside the tree now vetoes in-repo targets
  for member calls through it, exactly as `require( "pkg" )` and `import * as ns from "pkg"` already did. The call is
  counted `external=`.
- A bare specifier counts as outside when no tsconfig path, workspace package or project config places it in the
  tree and a `package.json` at or above the importing file declares it as a dependency from a registry or git (any
  version spec except `workspace:`, `file:`, `link:` or `portal:`). Before, a tree directory or file stem with the same
  spelling (`test/vitest/`) kept such an import undecided; such an import also vetoes member calls through it
  (`vi.fn()`).
- A member call whose method only shares its spelling with a name the file imports from outside (`Panel.render()`
  beside `import { render } from "@solidjs/web"`) is no longer counted external because of that import; its receiver
  decides.

Measured on openclaw (TypeScript, 5.65 M call sites, `--pin-census`, base vs head): 660,884 bound call sites and
320,227 declined, unresolved or undefined sites became `external=`. The bound sites include 646,174 single-target
edges (593,076 of them vitest `expect( … )` calls onto one object-literal method) and 11,058 split sites carrying
93,866 edges. The member-call rule moves 2,514 sites out of `external=`: 850 by-name rows and the rest declined. No
edge was retargeted. A hand check of 50 removed edges and 20 new `external=` sites found no true edge lost. `--callers` on an in-repo `resolve` in scripts/perf/ fell from 636 callers to 93, and on an in-repo
`existsSync` from 1,942 to 57. vllm is byte-identical (five verbs). On the ripwire repository only the gauges move:
four `axios.get`/`axios.post` calls in a test fixture (`import axios from 'axios'`) become `external=`.

What it does not do: a bare specifier that no `package.json` above the importer declares, and whose spelling a
directory or file of the tree shares, stays undecided. Python and Go receivers typed by an outside type are not
covered here.
