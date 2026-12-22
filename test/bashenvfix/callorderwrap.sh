#!/bin/bash
# Review of #1026: a function that runs its arguments may call any function, wherever it is called.
cw_run() { "$@"; }
cw_late() { : "${CW_LATE:?}"; }
cw_run true
CW_LATE=1
cw_late
