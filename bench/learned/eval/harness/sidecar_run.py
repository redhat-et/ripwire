#!/usr/bin/env python3
# sidecar_run.py — run the UNMODIFIED bench/locbench/run_locbench.py main() and record, per instance, what its JSON
# drops: the rank of EVERY gold edit function (including ones the parser never emitted, which stay None = miss), the
# per-gold primary-file ranks, and the arm's top candidates. It changes no scoring, no flag, no default: it wraps three
# module functions with pass-through recorders, so the harness's own printed report and --json-out are byte-for-byte
# what a direct run would produce.
#
# usage (from the repo root):
#   RIPWIRE=<binary> python3 bench/learned/eval/harness/sidecar_run.py SIDECAR.json <run_locbench args...>
import json, os, sys

sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "..", "locbench" ) )   # bench/locbench/run_locbench.py
import run_locbench as R

SIDE = {}
CUR = { "id": None, "in_covered": False }

_gold, _covered, _func_ranks, _file_ranks, _parse = R.gold_for_instance, R.covered, R.func_ranks, R.file_ranks, R.parse_candidates

def gold_for_instance( inst, dataset ):
    out = _gold( inst, dataset )
    CUR["id"] = inst["instance_id"]
    SIDE[CUR["id"]] = dict( gold_funcs=out[1], arms=[] )
    return out

def covered( universe_candidates, gold_funcs, universe_files ):
    CUR["in_covered"] = True
    try:
        out = _covered( universe_candidates, gold_funcs, universe_files )
    finally:
        CUR["in_covered"] = False
    rec = SIDE[CUR["id"]]
    rec["universe_files"] = universe_files          # kept only in memory; needed for the unique-basename rule
    rec["gold_basename_counts"] = { os.path.basename( R.norm_path( g[0] ) ): sum( os.path.basename( f ) == os.path.basename( R.norm_path( g[0] ) ) for f in universe_files ) for g in gold_funcs }
    return out

def parse_candidates( xml, repo_path ):
    out = _parse( xml, repo_path )
    rec = SIDE.get( CUR["id"] )
    if rec is not None and not CUR["in_covered"] and "universe_files" in rec and rec.get( "_uni_seen" ):
        rec["arms"].append( dict( top=[ ( c["path"], c["name"], c["canon"] ) for c in out[:50] ] ) )
    elif rec is not None:
        rec["_uni_seen"] = True                        # the first parse per instance is the coverage universe
    return out

def file_ranks( ranked_files, gold_files, universe_files ):
    out = _file_ranks( ranked_files, gold_files, universe_files )
    rec = SIDE[CUR["id"]]
    if rec["arms"] and "primary_file_ranks" not in rec["arms"][-1]:   # first call per arm = primary gold files
        rec["arms"][-1]["primary_file_ranks"] = { g: r for g, r in zip( list( gold_files ), out ) }
    return out

def func_ranks( candidates, gold_funcs, universe_files ):
    out = _func_ranks( candidates, gold_funcs, universe_files )
    rec = SIDE.get( CUR["id"] )
    if rec is not None and not CUR["in_covered"] and rec["arms"]:
        # The harness scores only the parser-covered subset; LocAgent's strict Acc counts every gold function.
        full = _func_ranks( candidates, rec["gold_funcs"], universe_files )
        rec["arms"][-1]["all_gold_func_ranks"] = full
    return out

R.gold_for_instance, R.covered, R.func_ranks, R.file_ranks, R.parse_candidates = gold_for_instance, covered, func_ranks, file_ranks, parse_candidates

if __name__ == "__main__":
    side_out = sys.argv[1]
    sys.argv = [ "run_locbench.py" ] + sys.argv[2:]
    try:
        R.main()
    finally:
        for rec in SIDE.values():
            rec.pop( "universe_files", None ); rec.pop( "_uni_seen", None )
        with open( side_out, "w" ) as fh:
            json.dump( SIDE, fh )
        print( f"wrote sidecar {side_out} ({len( SIDE )} instances)", file=sys.stderr )
