### Added — `--quality-delta` states a change's dependency additions, removals, downgrades and loosenings

A diff that changes a manifest now gets a `<deps>` section: one `<dep>` per change, with the manifest line
(`p=`), the package, its version text before and after, and the table it sits in. It reads package.json,
Cargo.toml, pyproject.toml (PEP 621 and Poetry), requirements*.txt, go.mod and CMakeLists.txt (`find_package`,
`FetchContent_Declare` `GIT_TAG`); lockfiles are not read. A downgrade is a range whose lowest admitted version
fell; a loosen is a floor dropped, or a ceiling raised over the same floor; an upgrade or a tightening prints
nothing. An add points at what the tree already has: `in_tree=` when the package is this repo's own,
`declared_in=` when another manifest here already declares it. The section is a statement of fact: never a
row, never in `regressions=`, never gating; the exit code is unchanged, and a diff that changes no manifest
prints the same bytes as before. Checked in the range form on real history: over 46 manifest-changing commits
of semantic-router and 17 of ripwire's, no printed fact was wrong (each matched a hand-checked reading of its
diff). Across 350 recorded agent sessions no diff touched a manifest, so the section mostly speaks on human and
dependency-bot changes.
