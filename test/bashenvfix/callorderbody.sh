#!/bin/bash
# #1015 review: a function whose body is not a { … } group (if/fi, ( … ), while, …). Since #1029 an `if … fi` body is
# tracked: a write inside it is the function's own, not a top-level cover, so the rule stays on (CO_BODY below). A
# `( … )` body the call graph cannot name still turns the rule off for the file: every read below stays (CO_TOP).
co_needs() { : "${CO_BODY:?}"; }
co_set() if true; then CO_BODY=1; fi
co_needs
co_sub() ( CO_SUB=1 )
co_after() { : "${CO_SUB:?}"; }
co_top() { : "${CO_TOP:?}"; }
CO_TOP=1
co_top
