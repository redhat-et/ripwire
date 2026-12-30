#!/bin/bash
# #1163 review, finding 2 (#1082): a command substitution at command position supplies the command NAME — the shape
# the scan already recognises and consumes (`f.cmd.hasWords = true`, command position cleared). The command it prints
# here is `f` (printf '\146'), so the function can run at the substitution's own line, before the read. The scan recorded no entry evidence
# for the #1082 rule, so the function looked never-called and its write stopped hiding the read. Fix B records that
# evidence in the new-rule-only channel (never dynamicCalls: #1015's certified spans must not move).
f() { CR_CMDNAME=internal; }
$(printf '\146')
echo "$CR_CMDNAME"
