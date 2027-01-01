#!/bin/bash
# #1163 sign-off (joyful): the PLAIN `eval` spelling was already a dynamic call before the fix, so this arm is the
# control — silent on the untouched tip and after. ONE spelling per file, for the reason in wrapeval-builtin.sh: a
# sibling site above this one would keep this arm silent even with plain-eval recording off (#1218 review's second
# probe). The argument is split-quoted as in the two wrapped files: the eval site is the only way in.
foo_we_plain() { CR_WE_PLAIN=1; }
eval 'foo_we_pl''ain'
: "${CR_WE_PLAIN:?}"
