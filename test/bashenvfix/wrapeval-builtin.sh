#!/bin/bash
# #1163 sign-off (joyful) / #1082: a WRAPPED `eval` runs text the scan never reads, and that text may call any function
# here, so a write reachable only through it must not be dropped — the site goes in `sources` (never `dynamicCalls`).
# ONE spelling per file: the reach fold takes the minimum position over ONE file's sites and lowers every function in
# that file that has no site of its own, so a sibling spelling above this one keeps this arm silent even with its own
# recording disabled (#1218 review: `command eval` recording off still left CR_WE_COMMAND absent). The #1163 review's
# fixture inventory states the same rule for `source` shapes. The argument is split-quoted so the target name never
# appears as one word — the eval site is the only way in.
foo_we_builtin() { CR_WE_BUILTIN=1; }
builtin eval 'foo_we_buil''tin'
: "${CR_WE_BUILTIN:?}"
