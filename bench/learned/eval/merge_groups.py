#!/usr/bin/env python3
# merge_groups.py — rebuild <prefix>.json / _sidecar.json / _ext.json from an eval.py scratch dir whose run FAILED on some groups
# (eval.py keeps every group's out.json/side.json/ext when any group fails). Failed groups are listed in <prefix>_excluded.json.
#   merge_groups.py <scratch-dir> <rows.json> <prefix>
import json, os, sys, glob
scratch, rows_f, prefix = sys.argv[1:4]
rows = json.load( open( rows_f ) ); pos = { r["instance_id"]: n for n, r in enumerate( rows ) }
merged, side, ext, inst, excluded = None, {}, {}, [], []
for g in sorted( glob.glob( os.path.join( scratch, "g*" ) ) ):
    ids = [ l.strip() for l in open( os.path.join( g, "ids.txt" ) ) if l.strip() ]
    # accepted = the worker exited 0 (the rc file eval.py writes; scratch dirs from before it existed fall back to out.json) and every
    # artifact loads; a group the evaluator rejected, or one with a missing/torn sidecar, is excluded instead of aborting the merge
    rcf = os.path.join( g, "rc" )
    if os.path.exists( rcf ) and open( rcf ).read().strip() != "0": excluded += ids; continue
    try:
        run = json.load( open( os.path.join( g, "out.json" ) ) ); sd = json.load( open( os.path.join( g, "side.json" ) ) )
        ex = json.load( open( os.path.join( g, "side.json.ext.json" ) ) )
    except ( OSError, ValueError ):
        excluded += ids; continue
    side.update( sd ); ext.update( ex ); inst += run["instances"]
    if merged is None: merged = { k: v for k, v in run.items() if k != "instances" }
    else:
        merged["n_scored"] += run["n_scored"]
        for sect in ( "skipped", "coverage" ):
            for k, v in run[sect].items(): merged[sect][k] += v
        for arm, acc in run["arms"].items():
            for k, v in acc.items(): merged["arms"][arm][k] += v
inst.sort( key=lambda i: pos[i["instance_id"]] ); merged["instances"] = inst
merged["eval_meta"] = dict( merged_from=scratch, excluded=excluded )
json.dump( merged, open( prefix + ".json", "w" ), indent=2 )
json.dump( { i: side[i] for i in sorted( side, key=pos.get ) }, open( prefix + "_sidecar.json", "w" ) )
json.dump( ext, open( prefix + "_ext.json", "w" ) ); json.dump( excluded, open( prefix + "_excluded.json", "w" ) )
print( f"merged {len( inst )} instances; excluded {excluded}" )
