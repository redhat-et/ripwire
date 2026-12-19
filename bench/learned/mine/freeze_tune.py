#!/usr/bin/env python3
# freeze_tune.py — freeze build_tune.py's output as the 0.7.3 TUNING set (tune/LOCK.json). Its file names never match
# the harness's Loc-Bench --n lookup (rows_czlll__Loc-Bench_V1_test_<N>.json), so it cannot be mistaken for the frozen held-out set.
import datetime, hashlib, json, os, sys
HERE = os.path.dirname( os.path.abspath( __file__ ) )   # the miner scripts (mine.py, gold.py, build_tune.py, this file)
sys.path.insert( 0, os.path.join( HERE, ".." ) )
import learned_paths as LP
T = LP.TUNE                                              # build_tune.py output in, the frozen tune set out
b = json.load( open( os.path.join( T, "built_K20.json" ) ) )
rows = [ r for repo in sorted( b["repos"] ) for r in b["repos"][repo]["instances"] ]
rows.sort( key=lambda r: ( r["repo"].lower(), r["pr_number"] ) )
ids = [ r["instance_id"] for r in rows ]; assert len( set( ids ) ) == len( ids )
frozen = json.load( open( os.path.join( LP.HELDOUT, "fresh", "dataset", "rows_czlll__Loc-Bench_V1_test_253.json" ) ) )
fz = { r["instance_id"] for r in frozen }; fi = { ( r["repo"], r["issue_number"] ) for r in frozen }
assert not ( fz & set( ids ) ) and not any( ( r["repo"], r["issue_number"] ) in fi for r in rows ), "overlap with the frozen set"
for i, r in enumerate( rows ): r["__index_level_0__"] = i
N = len( rows ); rp = os.path.join( T, f"rows_ripwire_tune_v073_{N}.json" ); ip = os.path.join( T, "tune_ids.txt" )
if os.path.exists( os.path.join( T, "LOCK.json" ) ): raise SystemExit( "already frozen" )
open( rp, "w" ).write( json.dumps( rows ) ); open( ip, "w" ).write( "\n".join( ids ) + "\n" )
stats = {}
for v in b["repos"].values():
    for k, n in v["stats"].items(): stats[k] = stats.get( k, 0 ) + n
sha = lambda p: hashlib.sha256( open( p, "rb" ).read() ).hexdigest()
per = {}
for r in rows: per[r["repo"]] = per.get( r["repo"], 0 ) + 1
lock = dict( name="ripwire-tune-v073 (0.7.3 tuning set; NOT held out)", frozen_at=datetime.datetime.now( datetime.timezone.utc ).isoformat( timespec="seconds" ),
    n_instances=N, n_repos=len( per ), per_repo_max=max( per.values() ), rows_file=os.path.basename( rp ), rows_sha256=sha( rp ), ids_sha256=sha( ip ),
    built_sha256=sha( os.path.join( T, "built_K20.json" ) ), candidates_sha256=sha( os.path.join( T, "candidates.json" ) ),
    miner_sha256={ f: sha( os.path.join( HERE, f ) ) for f in ( "mine.py", "gold.py" ) } | { f: sha( os.path.join( HERE, f ) ) for f in ( "build_tune.py", "freeze_tune.py" ) },
    disjointness="no instance, PR or closing issue shared with the frozen fresh set (dataset/LOCK.json, 253); SAME repositories and window, "
                 "so instance-disjoint but not repo-disjoint: a repo-level effect fitted here can leak into fresh-253 scores",
    selection="mine.py stage-2 rule unchanged (M1,M2,D1,D2,G1); salt 'ripwire-tune-v073'; K=20 per repo; first k of a repo = its K=k subset",
    filter_counts=stats, held_out="dataset/ (fresh-253) stays the only held-out set: never fit, tune or select on it" )
json.dump( lock, open( os.path.join( T, "LOCK.json" ), "w" ), indent=1 )
for p in ( rp, ip, os.path.join( T, "LOCK.json" ) ): os.chmod( p, 0o444 )
print( json.dumps( { k: lock[k] for k in ( "n_instances", "n_repos", "per_repo_max", "filter_counts" ) }, indent=1 ) )
