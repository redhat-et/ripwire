#!/bin/bash
# Review of #1026: eval may call any function.
ce_ev() { : "${CE_EV:?}"; }
eval "$2"
CE_EV=1
ce_ev
