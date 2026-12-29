#!/bin/bash
# #1163 review: the two spellings that already recorded a source site, kept as controls — Fix A moves the record
# beside a call candidate, it must not lose the site, and a `.` word is not a plain name, so only `source` gains the
# call (a `.` function can never be followed: '.' is not an identifier byte). srclib.sh calls f and g, so both writes
# can land before their reads.
f() { CR_PLAIN=1; }
g() { CR_DOT=1; }
source ./srclib.sh
. ./srclib.sh
echo "$CR_PLAIN"
echo "$CR_DOT"
