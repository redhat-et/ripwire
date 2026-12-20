#!/usr/bin/env python3
# f1_filter.py — training pairs for the fine-tuned cross-encoder: snapshot the mined pairs, drop every repo that appears in ANY
# evaluated set (by repo name, case-insensitive; owner ignored so forks with the same repo name are excluded too), then the brief's
# quality filters. Writes ft/data/pairs_filtered.jsonl (+ ft/data/filter_stats.json). Reads only; writes only under ft/.
#   python3 f1_filter.py
import json, os, sys, collections, hashlib
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
FT = LP.at( "LEARNED_FT", "ft" )
S = LP.ROOT
# every evaluated set's rows (the research run also listed each set's alias copies; they hold the same repos, so per_set_repos
# below has fewer keys and the same union)
EVAL_SETS = [
    LP.TUNE_ROWS,
    LP.LOCBENCH_ROWS,
    os.path.join( LP.DEV, "frozen", "ds", "rows_dev_mined.json" ),
    os.path.join( LP.HELDOUT, "fresh", "dataset", "rows_czlll__Loc-Bench_V1_test_253.json" ),
    os.path.join( LP.HELDOUT, "fresh2", "dataset", "rows_czlll__Loc-Bench_V1_test_301.json" ),
    os.path.join( LP.HELDOUT, "fresh3", "dataset", "rows_czlll__Loc-Bench_V1_test_300.json" ),   # sealed: read for its repos only
]
SRC = [ os.path.join( LP.PAIRS, "ext", "pairs_ext.jsonl" ), os.path.join( LP.PAIRS, "pairs.jsonl" ) ]

full, short = set(), set()
per_set = {}
for f in EVAL_SETS:
    rs = { r["repo"].lower() for r in json.load( open( f ) ) }
    per_set[os.path.relpath( f, S ) if f.startswith( S ) else f] = len( rs )
    full |= rs; short |= { r.split( "/", 1 )[1] for r in rs }

st = collections.Counter(); seen = set(); keep = []; excl_by = collections.Counter()
for src in SRC:
    for line in open( src ):
        try:
            r = json.loads( line )
        except Exception:
            st["unparsable line (fetch still appending)"] += 1; continue
        if r.get( "status" ) != "ok": continue
        k = ( r["repo"].lower(), str( r["pr"] ) )
        if k in seen: st["duplicate (repo, pr) across files"] += 1; continue
        seen.add( k ); st["ok"] += 1
        repo = r["repo"].lower(); name = repo.split( "/", 1 )[1]
        if repo in full: st["excluded: repo in an evaluated set"] += 1; excl_by["exact"] += 1; continue
        if name in short: st["excluded: same repo name (fork/rename)"] += 1; excl_by["name"] += 1; continue
        issue = ( r.get( "title" ) or "" ) + "\n" + ( r.get( "body" ) or "" )
        if len( issue.strip() ) < 100: st["dropped: issue < 100 chars"] += 1; continue
        ef = r.get( "edit_functions" ) or []
        if len( ef ) > 20: st["dropped: > 20 edited functions"] += 1; continue
        if not ef: st["dropped: no edited function"] += 1; continue
        r["_src"] = os.path.basename( src ); keep.append( r )
st["kept"] = len( keep )
st["kept repos"] = len( { r["repo"].lower() for r in keep } )
os.makedirs( f"{FT}/data", exist_ok=True )
with open( f"{FT}/data/pairs_filtered.jsonl", "w" ) as fh:
    for r in keep: fh.write( json.dumps( r ) + "\n" )
info = dict( stats=dict( st ), eval_repo_names=len( short ), eval_repos_full=len( full ), per_set_repos=per_set,
             snapshot_sha=hashlib.sha256( open( SRC[0], "rb" ).read() ).hexdigest()[:16] )
json.dump( info, open( f"{FT}/data/filter_stats.json", "w" ), indent=1 )
print( json.dumps( info, indent=1 ) )
