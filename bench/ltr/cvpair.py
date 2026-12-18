#!/usr/bin/env python3
# cvpair.py — repo-held-out CV of the shipped recipe on TWO sets at once (Loc-Bench 560 + tune), comparing models on the SAME rows:
#   base      no reranker (the dumped order)
#   shipped   a fixed model.json applied to these features (the shipped table; in-sample for every instance it was trained on)
#   retrain   the shipped recipe trained out of fold on THESE features (both sets' training-fold repos)
#   oldcv     (with --old-a/--old-b) the shipped recipe trained out of fold on OTHER dumps of the same instances (e.g. the 1,200-char
#             dumps the shipped table came from) and applied to these features: the shipped table's fold-matched twin
# Folds: sha256("ltr-cv-s<seed>\0" + repo) % 5 over both sets (lcurve.py --train-both), so a repo is held out of every model that
# scores it. Recipe: R=50, 300 trees, depth 3, lr 0.03, min-leaf 50, init rank_log:-2, tasks under 200 bytes neither trained nor
# reranked. Writes <out>_s<seed>.json = { set: { arm: { iid: verdicts } } }; pairs.py-ready files come from --emit.
#   cvpair.py <a.npz> <a-rows.json> <b.npz> <b-rows.json> <out-prefix> --seed S [--shipped model.json] [--old-a old_a.npz --old-b old_b.npz]
import argparse, hashlib, json, os, sys, time
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore
from lambdamart import LambdaMART, Tree

ap = argparse.ArgumentParser()
ap.add_argument( "a" ); ap.add_argument( "a_rows" ); ap.add_argument( "b" ); ap.add_argument( "b_rows" ); ap.add_argument( "out" )
ap.add_argument( "--seed", type=int, required=True ); ap.add_argument( "--shipped", default="" )
ap.add_argument( "--old-a", default="" ); ap.add_argument( "--old-b", default="" )
ap.add_argument( "--no-retrain", action="store_true" )   # score base/shipped (and oldcv) only
ap.add_argument( "--R", type=int, default=50 ); ap.add_argument( "--min-chars", type=int, default=200 )
a = ap.parse_args()

lbscore.ROWS = a.a_rows; lbscore.row_by(); lbscore._row_by.update( { r["instance_id"]: r for r in json.load( open( a.b_rows ) ) } )
METS = ( "file@1", "file@5", "file@10", "fn@5", "fn@10", "module@10" )

def load_pair( pa, pb ):
    A, B = np.load( pa ), np.load( pb )
    names = [ str( n ) for n in A["feat_names"] ]; assert [ str( n ) for n in B["feat_names"] ] == names
    ma, mb = json.loads( str( A["meta"] ) ), json.loads( str( B["meta"] ) )
    D = dict( X=np.concatenate( [ A["X"], B["X"] ] ), y=np.concatenate( [ A["y"], B["y"] ] ).astype( np.int64 ),
              qid=np.concatenate( [ A["qid"], B["qid"] + len( ma ) ] ), rank=np.concatenate( [ A["rank"], B["rank"] ] ),
              gen=np.concatenate( [ A["gen"], B["gen"] ] ), path=np.concatenate( [ A["path"], B["path"] ] ),
              name=np.concatenate( [ A["name"], B["name"] ] ), canon=np.concatenate( [ A["canon"], B["canon"] ] ),
              names=names, meta=ma + mb, src=np.r_[np.zeros( len( ma ), np.int8 ), np.ones( len( mb ), np.int8 )] )
    # UTF-8 bytes, as the runtime gate counts them (ltrRerankApplies: task.size() >= kLtrMinTaskChars)
    qlen = np.array( [ len( " ".join( lbscore.row_by()[m["iid"]].get( "problem_statement", "" ).split() ).encode( "utf-8" ) ) for m in D["meta"] ] )
    D["eligible"] = qlen >= a.min_chars
    D["inset"] = ( ( D["gen"] & 1 ) == 1 ) & ( D["rank"] <= a.R ) & D["eligible"][D["qid"]]
    D["qfold"] = np.array( [ hashlib.sha256( ( f"ltr-cv-s{a.seed}\0" + m["repo"] ).encode() ).digest()[0] % 5 for m in D["meta"] ] )
    return D

N = load_pair( a.a, a.b )
names = N["names"]; INIT_F = names.index( "rank_log" )
O = load_pair( a.old_a, a.old_b ) if a.old_a else None
if O is not None: assert O["names"] == names

def fit( D, k ):
    tr = np.nonzero( ( D["qfold"][D["qid"]] != k ) & D["inset"] )[0]
    return LambdaMART( n_trees=300, max_depth=3, lr=0.03, min_leaf=50, init_feature=INIT_F, init_weight=-2.0 ).fit( D["X"][tr], D["y"][tr], D["qid"][tr] )

def score_q( qi, pred ):
    idx = np.nonzero( N["qid"] == qi )[0]; inset, rank, gen = N["inset"], N["rank"], N["gen"]
    s = idx[inset[idx]]; o = idx[~inset[idx]]
    s = s[np.lexsort( ( rank[s], -pred[s] ) )] if pred is not None and N["eligible"][qi] else s[np.argsort( rank[s], kind="stable" )]
    o = o[np.argsort( rank[o], kind="stable" )]
    o = o[( gen[o] & 1 ) == 1]
    order = np.r_[s, o]
    m = N["meta"][qi]; bc = m["bcount"]
    fr = lbscore.file_ranks( [ str( N["path"][i] ) for i in order[:200] ], m["primary"], lambda b: bc.get( b, 0 ) == 1 )
    top = [ ( str( N["path"][i] ), str( N["name"][i] ), str( N["canon"][i] ) ) for i in order[:50] ]
    return { k: bool( v ) for k, v in lbscore.score_rows( m["iid"], top, fr ).items() }

t0 = time.time()
preds = {}
if a.shipped:
    M = json.load( open( a.shipped ) ); assert M["feature_names"] == names
    p = M["params"]["init_weight"] * N["X"][:, M["params"]["init_feature"]].astype( np.float64 )
    for t in M["trees"]:
        tr = Tree(); tr.feature, tr.threshold, tr.left, tr.right, tr.leaf = t["feature"], t["threshold"], t["left"], t["right"], t["leaf"]
        p = p + tr.predict( N["X"] )
    preds["shipped"] = p
for arm, D in ( ( "retrain", None if a.no_retrain else N ), ( "oldcv", O ) ):
    if D is None: continue
    p = np.zeros( len( N["y"] ) )
    for k in range( 5 ):
        m = fit( D, k )
        te = np.nonzero( N["qfold"][N["qid"]] == k )[0]
        p[te] = m.predict( N["X"][te] )
        print( f"# seed {a.seed} {arm} fold {k}  {time.time() - t0:.0f}s", file=sys.stderr, flush=True )
    preds[arm] = p
out = { "args": vars( a ), "sets": {} }
for setno, setname in ( ( 0, "a" ), ( 1, "b" ) ):
    qs = [ qi for qi in range( len( N["meta"] ) ) if N["src"][qi] == setno ]
    S = { "base": { N["meta"][qi]["iid"]: score_q( qi, None ) for qi in qs } }
    for arm, p in preds.items():
        S[arm] = { N["meta"][qi]["iid"]: score_q( qi, p ) for qi in qs }
    out["sets"][setname] = S
    print( f"# seed {a.seed} set {setname} n={len( qs )}: " + "  ".join(
        f"{arm} " + " ".join( f"{k} {100.0 * sum( v[k] for v in S[arm].values() ) / len( qs ):.2f}" for k in METS ) for arm in S ), file=sys.stderr )
json.dump( out, open( f"{a.out}_s{a.seed}.json", "w" ) )
