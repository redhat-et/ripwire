#!/usr/bin/env python3
# cv.py — repository-grouped K-fold cross-validation of the LambdaMART reranker on a build_dataset.py .npz, scored with lbscore (the
# compare.py convention). Inference shape: the reranker re-orders the candidate SET (ranked head rows with rank <= R, plus generated
# rows when --gen) and every other row keeps its original order below it. Writes per-instance reranked tops so compare-style paired
# bootstrap can run against the base.
#   cv.py <data.npz> <out-prefix> [--R 300] [--gen] [--trees 200] [--depth 5] [--lr 0.1] [--min-leaf 50] [--trunc 30]
#                                   [--gains 0,1,3] [--folds 5] [--drop f1,f2] [--final <model.json>]
import argparse, hashlib, json, os, sys, time
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore
from lambdamart import LambdaMART

ap = argparse.ArgumentParser()
ap.add_argument( "data" ); ap.add_argument( "out" )
ap.add_argument( "--R", type=int, default=300 ); ap.add_argument( "--gen", action="store_true" )
ap.add_argument( "--trees", type=int, default=200 ); ap.add_argument( "--depth", type=int, default=5 )
ap.add_argument( "--lr", type=float, default=0.1 ); ap.add_argument( "--min-leaf", type=int, default=50 )
ap.add_argument( "--l2", type=float, default=1.0 ); ap.add_argument( "--trunc", type=int, default=30 )
ap.add_argument( "--gains", default="0,1,3" ); ap.add_argument( "--folds", type=int, default=5 )
ap.add_argument( "--drop", default="" ); ap.add_argument( "--ff", type=float, default=1.0 )
ap.add_argument( "--final", default="" )
ap.add_argument( "--init", default="" )
ap.add_argument( "--min-chars", type=int, default=0 )   # tasks shorter than this are neither trained on nor reranked (C++ applies the same cut)            # residual learning: start every row at init_w * feature (e.g. rank_log:-2)
a = ap.parse_args()

D = np.load( a.data )
X, y, qid, rank, gen = D["X"], D["y"].astype( np.int64 ), D["qid"], D["rank"], D["gen"]
path, name, canon = D["path"], D["name"], D["canon"]
names = list( D["feat_names"] ); meta = json.loads( str( D["meta"] ) )
drop = [ names.index( f ) for f in a.drop.split( "," ) if f ]
keepf = [ i for i in range( len( names ) ) if i not in drop ]
init_f, init_w = ( None, 0.0 )
if a.init:
    fn_, w_ = a.init.split( ":" ); init_f, init_w = keepf.index( names.index( fn_ ) ), float( w_ )

inset = ( ( gen & 1 ) == 1 ) & ( rank <= a.R )
if a.gen: inset |= ( gen & 1 ) == 0
qlen = np.array( [ len( " ".join( lbscore.row_by()[m["iid"]].get( "problem_statement", "" ).split() )[:1200] ) for m in meta ] )
inset &= ( qlen >= a.min_chars )[qid]
def fold_of( repo ): return hashlib.sha256( ( "ltr-cv\0" + repo ).encode() ).digest()[0] % a.folds
qfold = np.array( [ fold_of( m["repo"] ) for m in meta ] )
rfold = qfold[qid]

def rerank_and_score( qi, pred ):
    idx = np.nonzero( qid == qi )[0]
    s = idx[inset[idx]]; o = idx[~inset[idx]]
    s = s[np.lexsort( ( rank[s], -pred[s] ) )] if pred is not None else s[np.argsort( rank[s], kind="stable" )]
    o = o[np.argsort( rank[o], kind="stable" )]
    o = o[( gen[o] & 1 ) == 1]                               # generated rows outside the set are not answer rows
    order = np.r_[s, o]
    m = meta[qi]
    bc = m["bcount"]
    fr = lbscore.file_ranks( [ str( path[i] ) for i in order[:200] ], m["primary"], lambda b: bc.get( b, 0 ) == 1 )
    top = [ ( str( path[i] ), str( name[i] ), str( canon[i] ) ) for i in order[:50] ]
    return lbscore.score_rows( m["iid"], top, fr ), top, fr

t0 = time.time()
pred = np.zeros( len( y ) )
gains = tuple( float( v ) for v in a.gains.split( "," ) )
for k in range( a.folds ):
    tr = ( rfold != k ) & inset
    te = ( rfold == k )
    m = LambdaMART( n_trees=a.trees, max_depth=a.depth, lr=a.lr, min_leaf=a.min_leaf, l2=a.l2, trunc=a.trunc, gains=gains,
                    feature_fraction=a.ff, init_feature=init_f, init_weight=init_w ).fit( X[tr][:, keepf], y[tr], qid[tr] )
    pred[te] = m.predict( X[te][:, keepf] )
    print( f"# fold {k}: train rows {tr.sum()} test queries {( qfold == k ).sum()}  {time.time() - t0:.0f}s", file=sys.stderr, flush=True )

base, cand, per = {}, {}, {}
for qi, m in enumerate( meta ):
    base[m["iid"]], _, _ = rerank_and_score( qi, None )
    cand[m["iid"]], top, fr = rerank_and_score( qi, pred if qlen[qi] >= a.min_chars else None )
    per[m["iid"]] = dict( top=top, primary_file_ranks=fr )
n = len( meta )
line = []
for met in ( "file@1", "file@5", "file@10", "fn@5", "fn@10", "module@10" ):
    b = 100.0 * sum( base[i][met] for i in base ) / n; c = 100.0 * sum( cand[i][met] for i in cand ) / n
    line.append( f"{met} {b:.2f} -> {c:.2f} ({c - b:+.2f})" )
print( f"CV n={n} R={a.R} gen={a.gen} trees={a.trees} depth={a.depth} lr={a.lr} leaf={a.min_leaf} trunc={a.trunc} gains={a.gains} drop={a.drop} init={a.init} minc={a.min_chars}: " + "; ".join( line ) )
json.dump( dict( base=base, cand=cand, per=per, args=vars( a ) ), open( a.out + ".json", "w" ) )
