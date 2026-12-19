#!/usr/bin/env python3
# ifm_lbtune.py — a post-hoc check of bench/learned/INPUTS_FROM_MISSES.md section 6: the Loc-Bench TUNE split as a second Loc-Bench
# set. The signals were designed on the mined tune sets, and the (d) tables and (e) weights were fitted on them plus 7 Loc-Bench tune
# rows; those 7 are left out here. Not pre-registered. The first pass and the shipped stage-2 table were TRAINED on this split, so
# the base order is in-sample for the pipeline; only the signals, the tables and the weights are out of sample.
#   ifm_lbtune.py FIT_WORK W.json S2DIR OUTPREFIX      FIT_WORK = the IFM_WORK whose cache holds the 7 fitted-on rows
# Its own cache goes to $IFM_WORK/lbtune (so the tune cache the fits read is not touched).
import os, sys, pickle
fit_work, wp, s2dir, outp = sys.argv[1:5]
used = { i["iid"] for i in pickle.load( open( os.path.join( fit_work, "cache", "tune_lb_tune.pkl" ), "rb" ) ) }
os.environ["IFM_WORK"] = os.path.join( os.environ["IFM_WORK"], "lbtune" )
import ifm_screen as SC
load = SC.load
SC.load = lambda split, sets=None: [ i for i in load( "tune", [ "lb_tune" ] ) if i["iid"] not in used ]
print( f"# Loc-Bench tune, minus the {len( used )} rows the tables were fitted on" )
SC.cmd_auc( "tune", outp + "_auc.json", None )
SC.cmd_lin( wp, outp + "_lin.json", None )
SC.cmd_s2( s2dir, outp + "_s2.json", None, "tune" )
