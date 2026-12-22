#!/bin/bash
# Review of #1026: a command word the scan cannot name ("$1") may call any function.
cd_after() { : "${CD_AFTER:?}"; }
CD_AFTER=1
"$1"
cd_arg() { : "${CD_ARG:?}"; }
CD_ARG=1
cd_arg
cd_after
