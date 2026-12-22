### Fixed — `--affected` walks a changed helper that lives in a test tree

A file under `test/` or `tests/` that is not a test by its language's own naming rule (a Go file without `_test.go`, a
Python file not named `test*.py`, a Java class not named `*Test`/`Test*`/`*IT`, a Ruby or JS/TS file without the
`_spec`/`_test`/`.test.`/`.spec.` name, and not jest's bare `test.js`/`spec.ts`) is a helper. `--affected` used to
list such a changed helper as a test and never walk it, so on kubernetes `--affected=test/e2e/common/node/framework/cgroups/cgroups.go,…` answered
`seed_test_files="7" reached="0"` and never named `cgroups_test.go`. The helper is now still listed and also seeds the
caller walk and the partner rule; the root says how many with `seed_test_helpers=N` (absent at zero). C/C++, Bash,
Rust and C# test trees, and JS/TS `__tests__/`, are unchanged: their directory is their convention. Measured on 30
fix commits each (count only): kubernetes 26/30 → 27/30 fix tests listed, django 23/30 → 24/30, no commit lost a
hit, median selected share unchanged (0.66%, 2.70%). Answers whose changed files hold no such helper are
byte-identical. Gate: `test/affectedhelpercheck.sh`.
