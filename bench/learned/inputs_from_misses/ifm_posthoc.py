#!/usr/bin/env python3
# ifm_posthoc.py — the post-hoc stage-2 replay of bench/learned/INPUTS_FROM_MISSES.md section 6: the (d) tables refitted on ALL tune
# (the mined tune sets and the whole Loc-Bench tune split, as the shipped table was trained), read on dev-A a second time.
# Not pre-registered: dev-A had been read when this was written.
#   ifm_posthoc.py OUT.json
# Reads the caches of ifm_screen.py ($IFM_WORK/cache: mined tune, dev-A) and of ifm_lbtune.py ($IFM_WORK/lbtune/cache: Loc-Bench tune).
import os, sys, json, pickle
import ifm_screen as SC
sys.path.insert( 0, os.path.join( SC.HERE, "..", "..", "stage2", "pooled" ) )
W = SC.WORK
ld = lambda f: pickle.load( open( f, "rb" ) )
tune = [ i for s in SC.TUNE if s != "lb_tune" for i in ld( os.path.join( W, "cache", f"tune_{s}.pkl" ) ) ] + ld( os.path.join( W, "lbtune", "cache", "tune_lb_tune.pkl" ) )
tune = [ i for i in tune if i["X"] is not None ]
dev = [ i for s in SC.DEVA if os.path.exists( os.path.join( W, "cache", f"devA_{s}.pkl" ) ) for i in ld( os.path.join( W, "cache", f"devA_{s}.pkl" ) ) if i["ngold"] ]
G = { "Loc-Bench dev-A": [ i for i in dev if i["set"] == "lb_devA" ], "mined dev-A": [ i for i in dev if i["set"] != "lb_devA" ], "both": dev }
ARMS = [ (), ( "title_cover", ), ( "seqrun", ), ( "qualcover", ), ( "prose_share", ), tuple( SC.S.SIGS ) ]
M = { SC.arm_name( a ): SC.fit_arm( tune, a ) for a in ARMS }
hit = { SC.arm_name( a ): { i["iid"]: float( SC.s2_fn10( i, M[SC.arm_name( a )], a ) ) for i in dev } for a in ARMS }
shipped = { i["iid"]: float( SC.fn10( i, i["final"] ) ) for i in dev }
print( f"# tables fitted on {len( tune )} tune issues; dev-A {len( dev )}\n| table | group | n | base22 fn@10 | with column | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
res = { "base22 vs shipped": SC.report( "base22 (against the shipped table)", { g: [ ( i["repo"], shipped[i["iid"]], hit["base22"][i["iid"]] ) for i in I ] for g, I in G.items() } ) }
for a in ARMS[1:]:
    n = SC.arm_name( a )
    res[n] = SC.report( "base22 + " + n, { g: [ ( i["repo"], hit["base22"][i["iid"]], hit[n][i["iid"]] ) for i in I ] for g, I in G.items() } )
    res[n + " vs shipped"] = SC.report( "base22 + " + n + " (against the shipped table)", { g: [ ( i["repo"], shipped[i["iid"]], hit[n][i["iid"]] ) for i in I ] for g, I in G.items() } )
json.dump( res, open( sys.argv[1], "w" ), indent=1 )
