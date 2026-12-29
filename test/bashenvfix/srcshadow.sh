#!/bin/bash
# #1163 review, finding 1 (#1082): Bash runs a user FUNCTION named `source` in place of the builtin, so the bare
# `source` below is a call of it. The scan recorded the word as a source site only, never as a call, so
# shellFollowedFunctions saw one mention with no call to explain it and refused to follow the function — which stopped
# #1015's called-after drop from hiding the read. Fix A: the source branch keeps the ordinary call candidate too. The
# one call follows the write, so the read is the script's again (absent).
source() { echo "$CR_SRC_SHADOW"; }
CR_SRC_SHADOW=1
source
