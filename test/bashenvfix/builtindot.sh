#!/bin/bash
# #1163 review, finding 3, the dot spelling: `builtin . FILE` is the same run as `builtin source FILE`, and Fix C must
# record the site at the `.` word too. srclib.sh calls `f`, so the read is the sourced file's, not a fresh
# read — `--flags` only ever gains reads, and this one must not be gained.
f() { CR_BUILTIN_DOT=1; }
builtin . ./srclib.sh
echo "$CR_BUILTIN_DOT"
