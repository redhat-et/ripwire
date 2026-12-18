#!/usr/bin/env python3
# compare.py — TRAIN deltas between two evaluator runs, with analyze.py's repository-clustered percentile bootstrap
# (B=2000, seed 20261210) applied PAIRED: each draw resamples repositories and takes candidate-rate minus baseline-rate
# over the same resampled instances.
#   compare.sh <baseline-prefix> <candidate-prefix> [ids-file]        (default ids: train_ids.txt, i.e. TRAIN only)
# A prefix P means P.json + P_sidecar.json (eval.sh output, or the frozen full560_for.json / full560_for_sidecar.json).
# Scoring is copied from analyze.py: LocAgent-exact (gold from edit_functions only; hit = min(k,|gold|) gold in top-k),
# files from the harness's per-gold-file rank, modules/functions from the stored top-50 candidate rows, plus the
# harness-strict file@10 and the all-gold func Acc@10 for reference.
import json, os, sys
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
from benchkit import gold_lists, cluster_boot   # bench/learned/benchkit.py: the gold canon and the clustered bootstrap, shared

HERE = os.path.dirname( os.path.abspath( __file__ ) )
ROWS = os.environ.get( "COMPARE_ROWS", LP.LOCBENCH_ROWS )
if len( sys.argv ) < 3: raise SystemExit( "usage: compare.sh <baseline-prefix> <candidate-prefix> [ids-file]" )
ids_file = sys.argv[3] if len( sys.argv ) > 3 else os.path.join( HERE, "train_ids.txt" )
if not os.path.exists( ids_file ):
    raise SystemExit( f"compare.py: no ids file {ids_file} (train_ids.txt is not shipped in this tree): pass the ids file as the third argument" )
# COMPARE_TUNE_IDS / COMPARE_TUNE_LABEL (round 2, 2026-12-11): name the CURRENT tuning set and its label. Unset = round 1
# (tuning set = train_ids.txt, label TRAIN) — byte-identical output to before. Unset and no train_ids.txt here: no tuning-set label.
tune_file = os.environ.get( "COMPARE_TUNE_IDS", os.path.join( HERE, "train_ids.txt" ) )
tune_label = os.environ.get( "COMPARE_TUNE_LABEL", "TRAIN" )
ids = [ l.strip() for l in open( ids_file ) if l.strip() ]
if "COMPARE_TUNE_IDS" in os.environ or os.path.exists( tune_file ):
    train = { l.strip() for l in open( tune_file ) if l.strip() }
    label = tune_label if set( ids ) <= train else "NOT-%s-ONLY (contains ids outside %s)" % ( tune_label, os.path.basename( tune_file ) )
else:
    label = "ids of %s (no tuning-set file to label against)" % os.path.basename( ids_file )
row_by = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }

def load( prefix ):
    run = json.load( open( prefix + ".json" ) ); side = json.load( open( prefix + "_sidecar.json" ) )
    return { i["instance_id"]: i for i in run["instances"] }, side

def qual( path, name, canon ):
    parts = canon.split( "::" )
    q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q

def la_hit( pred, gold, k ):
    top = pred[:k]
    return sum( g in top for g in gold ) == min( k, len( gold ) )

def score( iid, inst, side ):
    # → dict metric → bool | None (None = not in this metric's denominator)
    gfile, gmod, gfn = gold_lists( row_by[iid]["edit_functions"] )
    s = side[iid]; ar = s["arms"][0] if s["arms"] else dict( top=[], primary_file_ranks={} )
    fr = ar.get( "primary_file_ranks", {} )
    out = {}
    for k in ( 1, 5, 10 ):
        out[f"file@{k}"] = sum( fr.get( f ) is not None and fr[f] < k for f in gfile ) == min( k, len( gfile ) )
    out["multi-file all@10"] = out["file@10"] if len( gfile ) >= 2 else None
    out["multi-file any@10"] = any( fr.get( f ) is not None and fr[f] < 10 for f in gfile ) if len( gfile ) >= 2 else None
    pm, pf = [], []
    for path, name, canon in ar["top"]:
        q = qual( path, name, canon )
        m = path + ":" + q.split( "." )[0]; fn = path + ":" + q
        if m not in pm: pm.append( m )
        if fn not in pf: pf.append( fn )
    for k in ( 5, 10 ):
        out[f"fn@{k}"] = la_hit( pf, gfn, k ); out[f"module@{k}"] = la_hit( pm, gmod, k )
    a = inst[iid]["arms"]["for"] if iid in inst else None
    out["harness-strict file@10"] = bool( a and a["file_worst"] is not None and a["file_worst"] < 10 )
    if s["gold_funcs"]:
        ranks = ar.get( "all_gold_func_ranks" ) or [ None ] * len( s["gold_funcs"] )
        out["harness func Acc@10 (all gold)"] = all( r is not None and r < 10 for r in ranks )
    else: out["harness func Acc@10 (all gold)"] = None
    return out

( bi, bs ), ( ci, cs ) = load( sys.argv[1] ), load( sys.argv[2] )
miss_b = [ i for i in ids if i not in bs ]; miss_c = [ i for i in ids if i not in cs ]
if miss_b or miss_c:
    print( f"# WARNING: ids missing from baseline={len( miss_b )} candidate={len( miss_c )}; comparing the intersection only" )
use = [ i for i in ids if i in bs and i in cs ]
B = { i: score( i, bi, bs ) for i in use }; C = { i: score( i, ci, cs ) for i in use }
by_repo = {}
for i in use: by_repo.setdefault( row_by[i]["repo"], [] ).append( i )
repos = sorted( by_repo )

def rate( S, items, m ):
    v = [ S[i][m] for i in items if S[i][m] is not None ]
    return ( 100.0 * sum( v ) / len( v ), len( v ) ) if v else ( None, 0 )

def paired_delta( m, pick ):
    rb, rc = rate( B, pick, m )[0], rate( C, pick, m )[0]
    return rc - rb if rb is not None and rc is not None else None   # None: a draw with no instance in m's denominator is dropped

def paired_ci( m, nboot=2000, seed=20261210 ):
    return cluster_boot( by_repo, lambda pick: paired_delta( m, pick ), nboot, seed )

print( f"{label}: n={len( use )} instances, {len( repos )} repos   baseline={sys.argv[1]}   candidate={sys.argv[2]}" )
print( f"| metric ({label}) | n | baseline | candidate | delta (pp) | 95% paired repo-clustered bootstrap CI | flips +/- |" )
print( "|---|---|---|---|---|---|---|" )
for m in ( "file@10", "fn@10", "module@10", "multi-file all@10", "file@1", "file@5", "fn@5", "multi-file any@10",
           "harness-strict file@10", "harness func Acc@10 (all gold)" ):
    ( rb, n ), ( rc, _ ) = rate( B, use, m ), rate( C, use, m )
    if rb is None or rc is None:   # no instance in this metric's denominator (e.g. no multi-file issue): nothing to bootstrap
        print( f"| {m} | 0 | n/a | n/a | n/a | n/a | n/a |" ); continue
    lo, hi = paired_ci( m )
    up = sum( 1 for i in use if B[i][m] is False and C[i][m] is True ); dn = sum( 1 for i in use if B[i][m] is True and C[i][m] is False )
    print( f"| {m} | {n} | {rb:.1f}% | {rc:.1f}% | {rc-rb:+.2f} | [{lo:+.2f}, {hi:+.2f}] | +{up}/-{dn} |" )
