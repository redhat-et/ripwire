#!/bin/bash
# #1163 review, finding 3 (#1082): `builtin source FILE` runs the builtin past any user function. The scan reads only
# the command word, so the wrapped `source` was no site at all and the function looked never-called. Fix C records the
# source site at the wrapped word's own line/col and enclosing function; srclib.sh calls `f`, so the write can land
# before the read. No call record for the wrapped word: `builtin` bypasses functions, so nothing shadows it.
f() { CR_BUILTIN=1; }
builtin source ./srclib.sh
echo "$CR_BUILTIN"
