#!/usr/bin/env python3
# freeze.py — turn mine.py's build output into the frozen fresh set, BEFORE anything is scored on it:
#   dataset/rows_czlll__Loc-Bench_V1_test_<N>.json   rows in Loc-Bench V1's schema (the file name is the one the
#       unmodified harness's fetch_rows cache lookup expects for --n N; the CONTENT is the fresh set, see LOCK.json)
#   dataset/fresh_ids.txt                            instance ids, frozen order
#   dataset/LOCK.json                                sha256 of both, the mining rule, window, gold method, decision rule
import datetime, hashlib, json, os, subprocess, sys
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP

built, cands = sys.argv[1], sys.argv[2]
D = os.path.join( LP.HELDOUT, "fresh", "dataset" )
os.makedirs( D, exist_ok=True )
b = json.load( open( built ) )
rows = []
for repo in sorted( b["repos"] ):
    rows += b["repos"][repo]["instances"]
rows.sort( key=lambda r: ( r["repo"].lower(), r["pr_number"] ) )
ids = [ r["instance_id"] for r in rows ]
assert len( set( ids ) ) == len( ids )
for i, r in enumerate( rows ): r["__index_level_0__"] = i
N = len( rows )
assert N != 560, "N=560 would trip the harness's Loc-Bench V1 hash check"
rows_path = os.path.join( D, f"rows_czlll__Loc-Bench_V1_test_{N}.json" )
if os.path.exists( os.path.join( D, "LOCK.json" ) ): raise SystemExit( "already frozen: refusing to overwrite LOCK.json" )
open( rows_path, "w" ).write( json.dumps( rows ) )
open( os.path.join( D, "fresh_ids.txt" ), "w" ).write( "\n".join( ids ) + "\n" )
stats = {}
for v in b["repos"].values():
    for k, n in v["stats"].items(): stats[k] = stats.get( k, 0 ) + n
sha = lambda p: hashlib.sha256( open( p, "rb" ).read() ).hexdigest()
here = os.path.dirname( os.path.abspath( __file__ ) )
lock = dict(
    name="ripwire-fresh-v1 (LocBench-style held-out set)",
    frozen_at=datetime.datetime.now( datetime.timezone.utc ).isoformat( timespec="seconds" ),
    n_instances=N, n_repos=len( { r["repo"] for r in rows } ),
    rows_file=os.path.basename( rows_path ), rows_sha256=sha( rows_path ), ids_sha256=sha( os.path.join( D, "fresh_ids.txt" ) ),
    candidates_sha256=sha( cands ), built_sha256=sha( built ),
    miner_sha256={ f: sha( os.path.join( here, f ) ) for f in ( "mine.py", "gold.py", "freeze.py" ) },
    population="every repository in Loc-Bench V1 (czlll/Loc-Bench_V1 test, 165 repos)",
    window=dict( issue_created_min="2025-03-01", pr_merged="2025-03-01..2026-11-30",
                 why="Loc-Bench V1's newest instance was created 2025-02-07; CodeRankEmbed (nomic-ai, CoRNStack) was released 2024-12; "
                     "ripwire's 0.7.2 ranking sprint tuned on Loc-Bench V1 and an SFML C++ set only" ),
    selection=f"per repo, candidates in sha256('ripwire-fresh-v1\\0'+repo+'#'+pr) order, first K={b['K']} passing M1,M2,D1,D2,G1 (mine.py); "
              "K=2 was fixed from metadata-only candidate counts before any instance was built (pre-stated fallback K=3 if < 150; not triggered)",
    filter_counts=stats,
    gold_method="gold.py gold_by_compare(how=nocomment, deco=False, deleted=True): reproduces Loc-Bench V1 edit_functions exactly on 550/560 "
                "rows and added_functions on 556/560 (validate_gold2.py)",
    query="problem_statement = issue title + '\\n' + issue body (Loc-Bench V1's shape); ripwire harness query = first 1200 chars of the "
          "whitespace-collapsed text; CodeRankEmbed queries: full text (LocAgent) and the same 1200-char prefix",
    metrics="compare.py score(): LocAgent-exact file@k / module@k / fn@k (hit = min(k,|gold|) gold in top-k; gold from edit_functions)",
    decision_rule="Pre-registered before scoring: per metric, paired candidate-minus-CodeRankEmbed delta with 95% paired repository-clustered "
                  "bootstrap CI (B=2000, seed 20261210). 'beats' iff CI lower bound > 0; 'non-inferior (matches)' iff lower bound > -5 pp; "
                  "'worse' iff upper bound < 0; else inconclusive. Headline metrics: file@10 and fn@10. The CodeRankEmbed arm used for "
                  "the claim is the query variant that reproduces LocAgent's published Loc-Bench V1 numbers best (fixed after the 560 "
                  "reproduction, before fresh scoring).",
)
json.dump( lock, open( os.path.join( D, "LOCK.json" ), "w" ), indent=1 )
for p in ( rows_path, os.path.join( D, "fresh_ids.txt" ), os.path.join( D, "LOCK.json" ) ): os.chmod( p, 0o444 )
print( json.dumps( { k: lock[k] for k in ( "n_instances", "n_repos", "rows_sha256", "filter_counts" ) }, indent=1 ) )
