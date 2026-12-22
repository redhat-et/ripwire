#!/bin/bash
# Review of #1026: an unset or an empty assignment after the write ends it, so a later call reads an unset name.
cu_unset() { : "${CU_UNSET:?}"; }
CU_UNSET=1
unset CU_UNSET
cu_unset
cu_clear() { : "${CU_CLEAR:?}"; }
CU_CLEAR=1
CU_CLEAR=
cu_clear
cu_oneline() { : "${CU_ONELINE:?}"; }
CU_ONELINE=1; unset CU_ONELINE; cu_oneline
cu_fnunset() { : "${CU_FNUNSET:?}"; }
cu_dropper() { unset CU_FNUNSET; }
CU_FNUNSET=1
cu_dropper
cu_fnunset
# Control: an unset before the write leaves the rule as it was.
cu_ctl() { : "${CU_CTL:?}"; }
unset CU_CTL
CU_CTL=1
cu_ctl
