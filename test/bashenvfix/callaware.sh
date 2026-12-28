#!/bin/bash
# #1082 (reported by jflowers; the design round's census): a plain write inside a function body shadows a later
# top-level read ONLY when the function provably runs before the read. Never called, called after the read, or
# reachable only through an uncalled caller -> the read is the caller's. The seven scope.sh shapes are re-hosted
# here as the clean-file control: a called function's global write still hides the read. The known limits are
# pinned, not fixed: a call in a child shell (`( f )`, `f &`, `f | cat`, `$( f )`), a `trap`-only call, a
# redefinition, and a `source` the scan cannot read all keep today's silence (the design's section 7).

# Never called: the issue's two repro spellings.
ca_never() { CA_NEVER=1; }
: "${CA_NEVER:?}"
ca_nb_never() if true; then CA_NB_NEVER=1; fi
: "${CA_NB_NEVER:?}"

# Called, but only after the read: the read runs first.
ca_after() { CA_AFTER=1; }
: "${CA_AFTER:?}"
ca_after

# One read before the call (the caller's) and one after it (the script's).
ca_two() { CA_TWO=1; }
: "${CA_TWO:?}"
ca_two
: "${CA_TWO:?}"

# Read and call on one line, read first.
ca_line() { CA_LINE=1; }
: "${CA_LINE:?}"; ca_line

# A top-level write AFTER the read does not hide it; the function that writes is never called.
ca_top() { CA_TOP=1; }
: "${CA_TOP:?}"
CA_TOP=2

# Transitive: ca_trans_via calls ca_trans, and nothing calls ca_trans_via.
ca_trans() { CA_TRANS=1; }
ca_trans_via() { ca_trans; }
: "${CA_TRANS:?}"

# `declare -g` inside a function that never runs is still a global write the scan cannot see run.
ca_declg() { declare -g CA_DECLG=1; }
: "${CA_DECLG:?}"

# An `eval` inside a function nothing calls cannot have run: the read is the caller's. The target is not named
# anywhere (a name in an `eval` argument is not followed at all), so the dynamic call is the only way in.
ca_evtarget() { CA_EVFN=1; }
ca_evfn() { eval "$1"; }
: "${CA_EVFN:?}"

# Controls: the call does precede the read, so the write hides it (brace, non-brace, if, &&, same line, transitive,
# recursion).
ca_before() { CA_BEFORE=1; }
ca_before
: "${CA_BEFORE:?}"
ca_nb_before() if true; then CA_NB_BEFORE=1; fi
ca_nb_before
: "${CA_NB_BEFORE:?}"
ca_if() { CA_IF=1; }
if true; then ca_if; fi
: "${CA_IF:?}"
ca_and() { CA_AND=1; }
true && ca_and
: "${CA_AND:?}"
ca_same() { CA_SAME=1; }
ca_same; : "${CA_SAME:?}"
ca_trans_called() { CA_TRANS_CALLED=1; }
ca_trans_called_via() { ca_trans_called; }
ca_trans_called_via
: "${CA_TRANS_CALLED:?}"
ca_recur() { ca_recur; CA_RECUR=1; }
ca_recur
: "${CA_RECUR:?}"

# Pins (today's silence, deferred to a later lane): a call in a child shell does not reach the parent, but the scan
# records it as a plain call; a trap's word is not a call; a redefined name is not followed. Each read stays a
# requirement today and the arms pin that.
ca_child_sub() { CA_CHILD_SUB=1; }
( ca_child_sub )
: "${CA_CHILD_SUB:?}"
ca_child_bg() { CA_CHILD_BG=1; }
ca_child_bg &
wait
: "${CA_CHILD_BG:?}"
ca_child_pipe() { CA_CHILD_PIPE=1; }
ca_child_pipe | cat
: "${CA_CHILD_PIPE:?}"
ca_child_cmd() { CA_CHILD_CMD=1; }
ca_child_val=$( ca_child_cmd )
: "${CA_CHILD_CMD:?}"
ca_trap() { CA_TRAP=1; }
trap ca_trap EXIT
: "${CA_TRAP:?}"
ca_redef() { CA_REDEF=1; }
ca_redef() { :; }
ca_redef
: "${CA_REDEF:?}"

# The clean-file control: the seven scope.sh shapes, re-hosted where no untracked body stands the call rule down.
ca7_sub() { (local CA7_SUB=1); CA7_SUB=2; }
ca7_sub
: "${CA7_SUB:?}"
ca7_cmd() { v=$(local CA7_CMD=1; echo x); CA7_CMD=2; }
ca7_cmd
: "${CA7_CMD:?}"
ca7_pipe() { local CA7_PIPE=1 | cat; CA7_PIPE=2; }
ca7_pipe
: "${CA7_PIPE:?}"
ca7_glob() { local CA7_GLOB; declare -g CA7_GLOB=1; }
ca7_glob
: "${CA7_GLOB:?}"
ca7_gonly() { declare -g CA7_GONLY=1; }
ca7_gonly
: "${CA7_GONLY:?}"
ca7_bg() { local CA7_BG=1 & CA7_BG=2; wait; }
ca7_bg
: "${CA7_BG:?}"
ca7_glob2() { local CA7_GLOB2; declare -g CA7_GLOB2=1; CA7_GLOB2=local; }
ca7_glob2
: "${CA7_GLOB2:?}"

# Last, so its global widening reaches no arm above: a `source` the scan cannot read may call anything at its
# position, so the read stays absent (pinned: the target is not crawled).
ca_src() { CA_SOURCE=1; }
source ca_lib_absent.sh
: "${CA_SOURCE:?}"
