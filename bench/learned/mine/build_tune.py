#!/usr/bin/env python3
# build_tune.py — the 0.7.3 TUNING set: instance-disjoint from the frozen fresh set (dataset/LOCK.json), same miner.
# Reuses mine.py's stage-2 rule unchanged (M1,M2,D1,D2,G1, gold.py gold_by_compare) with three differences, fixed before building:
#   1. salt "ripwire-tune-v073" (not "ripwire-fresh-v1"), so the per-repo order is independent of the frozen set's
#   2. every candidate whose PR or closing issue is a frozen instance's PR or issue is removed first (no shared PR, no shared issue)
#   3. K=20 per repo (the frozen set used K=2); acceptance is in salted order, so the first k<=20 of a repo are exactly the K=k set
# Also: transient `gh api` failures are retried (the frozen build counted them as "D0 diff fetch fail").
#   python3 -I build_tune.py OUT.json
import json, os, sys, time
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, HERE )
import mine as M
M.SALT = "ripwire-tune-v073"
_sh = M.sh
def sh( args, cwd=None, timeout=1800 ):
    for attempt in range( 5 ):
        p = _sh( args, cwd=cwd, timeout=timeout )
        if p.returncode == 0 or args[0] != "gh" or "404" in ( p.stderr or "" ) or "422" in ( p.stderr or "" ): return p
        time.sleep( 20 * ( attempt + 1 ) )
    return p
M.sh = sh
sys.path.insert( 0, os.path.join( HERE, ".." ) )
import learned_paths as LP
frozen = json.load( open( os.path.join( LP.HELDOUT, "fresh", "dataset", "rows_czlll__Loc-Bench_V1_test_253.json" ) ) )
fpr = { ( r["repo"], r["pr_number"] ) for r in frozen }; fis = { ( r["repo"], r["issue_number"] ) for r in frozen }
cands = json.load( open( os.path.join( LP.TUNE, "candidates.json" ) ) )["cands"]
keep = [ c for c in cands if ( c["repo"], c["pr"] ) not in fpr and not any( ( c["repo"], i["number"] ) in fis for i in c["issues"] ) ]
filt = os.path.join( LP.TUNE, "candidates_minus_frozen.json" )
json.dump( dict( cands=keep, removed=len( cands ) - len( keep ) ), open( filt, "w" ) )
print( f"# {len( cands )} candidates, {len( cands ) - len( keep )} removed (frozen PR or issue), {len( keep )} kept", file=sys.stderr, flush=True )
M.build( filt, sys.argv[1], 20 )
