### Fixed — `builtin eval` / `command eval` no longer hide the writes of the function they can run

`--flags`' call-aware shadowing treats a function-body write as the script's only when the function can have run before
the read. A plain `eval` was already such a site; the wrapped spellings were not, because the word after `builtin` /
`command` never reached the command-position scan — so the function's write was dropped and a later read reported:
`foo(){ Q=1; }; builtin eval 'fo''o'; echo "$Q"` printed a `Q` finding although Bash sets it first, while the plain
spelling stayed silent (from joyful's #1163 sign-off). A wrapped `eval` now records the same rule evidence a wrapped
`source` does, at its own position and enclosing function (`src/darkflags.h`), beside the `dynamicCalls` channel and
never in it: #1015's certified spans are keyed on that channel alone, and the repo-wide `--flags` output is
byte-identical to the previous tip's. It does not read the eval text — the site is the conservative "may run any function
here" evidence, so it can keep a read silent, never fabricate one. The plain spelling, a `-v`/`-V` lookup and a
child-shell eval are unchanged; `test/bashenvcheck.sh` §20 holds all three spellings, the wrapped two red on `ff10656bc`.
