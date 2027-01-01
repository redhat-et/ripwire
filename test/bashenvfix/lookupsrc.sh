#!/bin/bash
# #1163 review, the TRUE POSITIVE that must stay: `command -v source` asks where `source` resolves; it runs nothing, so
# `f` never runs and the read is the caller's. The merge-base was silent here only because its lexical rule
# treated any function-body write as the script's (#1082's over-shadowing); the lane reports it, and Fix C's option
# skip must keep it reported — a lookup is never a site.
f() { CR_LOOKUP=1; }
command -v source
echo "$CR_LOOKUP"

# #1163 sign-off (joyful): a WRAPPED `eval` runs text the scan never reads, and that text may call any function here, so
# a write reachable only through it must not be dropped. `builtin eval` / `command eval` are the spellings that hid it;
# the plain spelling was already a dynamic call. Each argument is split-quoted so the target name never appears as one
# word — the eval site is the only way in. This file hosts them because it has no `source`/dynamic site above: a global
# widening at a smaller line would make every function run before the reads below and the arm vacuous (measured on
# callaware.sh, whose own `source` sits last for exactly that reason).
foo_we_builtin() { CR_WE_BUILTIN=1; }
builtin eval 'foo_we_buil''tin'
: "${CR_WE_BUILTIN:?}"
foo_we_command() { CR_WE_COMMAND=1; }
command eval 'foo_we_com''mand'
: "${CR_WE_COMMAND:?}"
foo_we_plain() { CR_WE_PLAIN=1; }
eval 'foo_we_pl''ain'
: "${CR_WE_PLAIN:?}"
