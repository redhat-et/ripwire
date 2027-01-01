#!/bin/bash
# #1163 review, the TRUE POSITIVE that must stay: `command -v source` asks where `source` resolves; it runs nothing, so
# `f` never runs and the read is the caller's. The merge-base was silent here only because its lexical rule
# treated any function-body write as the script's (#1082's over-shadowing); the lane reports it, and Fix C's option
# skip must keep it reported — a lookup is never a site.
f() { CR_LOOKUP=1; }
command -v source
echo "$CR_LOOKUP"
