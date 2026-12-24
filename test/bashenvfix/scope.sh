#!/bin/bash
# #700 / #701 (reported by jflowers): a `local` that ran in a child shell, and a `declare -g`, leave the name global.
sc_sub() { (local SC_SUB=1); SC_SUB=2; }
sc_sub
: "${SC_SUB:?}"
sc_cmd() { v=$(local SC_CMD=1; echo x); SC_CMD=2; }
sc_cmd
: "${SC_CMD:?}"
sc_pipe() { local SC_PIPE=1 | cat; SC_PIPE=2; }
sc_pipe
: "${SC_PIPE:?}"
sc_glob() { local SC_GLOB; declare -g SC_GLOB=1; }
sc_glob
: "${SC_GLOB:?}"
sc_gonly() { declare -g SC_GONLY=1; }
sc_gonly
: "${SC_GONLY:?}"
# Negatives: these reads stay requirements.
sc_plain() { local SC_PLAIN; SC_PLAIN=2; }
sc_plain
: "${SC_PLAIN:?}"
sc_inner() { (local SC_INNER; SC_INNER=2); }
sc_inner
: "${SC_INNER:?}"
sc_noloc() { (SC_NOLOC=2); }
sc_noloc
: "${SC_NOLOC:?}"
sc_rel() { local SC_REL; (declare -g SC_REL=1); SC_REL=2; }
sc_rel
: "${SC_REL:?}"
sc_twice() { (local SC_TWICE=1); local SC_TWICE; SC_TWICE=2; }
sc_twice
: "${SC_TWICE:?}"
# #720 review: `local X &` is a child shell too; `declare -g` sets the global even when a later write sets the local.
sc_bg() { local SC_BG=1 & SC_BG=2; wait; }
sc_bg
: "${SC_BG:?}"
sc_glob2() { local SC_GLOB2; declare -g SC_GLOB2=1; SC_GLOB2=local; }
sc_glob2
: "${SC_GLOB2:?}"
# Negatives: a { } group is no child shell; a child's later `local` ends before the function's; plain declare sets it.
sc_grp() { { local SC_GRP; }; SC_GRP=2; }
sc_grp
: "${SC_GRP:?}"
sc_outer() { local SC_OUTER; (local SC_OUTER); SC_OUTER=2; }
sc_outer
: "${SC_OUTER:?}"
sc_decl() { local SC_DECL; declare SC_DECL=1; }
sc_decl
: "${SC_DECL:?}"
# A40/A41 (#1083 re-review, joyful): the spaced-signature skip is LINE-aware. `isFunctionNext` survives the newline,
# so a subshell body on a LATER line at the SAME column as the signature `(` was skipped as the signature itself: no
# subshell frame opened, and its `local` leaked past the gate. Hosted here, not in nonbrace.sh: the same cases there
# mark that file's call graph untracked (`f ( )` + a subshell body IS `f() ( … )`) and stand the #1015 fold down,
# which its NB_CALLED_SET arm asserts is live.
f ( )
  ( local A40=1 )
: "${A40:?}"
function g ( )
           ( local A41=1 )
: "${A41:?}"

# B02 (#1083 B02 round, joyful): the `function` head's spaced signature on the CONTINUATION line. `function b02 \`
# records no signature on its own line (the head recognizer sees `\`, not `(`), and round 1's EOL clear then makes the
# next line's `( )` an empty subshell — which consumes the pending head, so the `{ … }` group's `local` leaks and the
# read vanishes. Joyful's rule: while a function head is pending, a `(` whose next non-blank byte is `)` is always the
# signature (Bash rejects an empty subshell). Hosted here, not nonbrace.sh, for the same reason as A40/A41: the pre-fix
# `( )` marks the file's call graph untracked, and this file's call-order surface is already stood down by A40.
function b02 \
( ) { local B02=1; }
: "${B02:?}"
