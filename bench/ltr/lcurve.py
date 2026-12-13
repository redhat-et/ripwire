#!/usr/bin/env python3
# lcurve.py — learning curve of the reranker: test metrics against the number of TRAINING INSTANCES, by model size, repo-grouped CV.
# For a seed: the 5-fold repo partition is salted by the seed (sha256("ltr-cv-s<seed>\0"+repo) mod 5), and in each fold N training
# instances are drawn (seeded) from the other folds' eligible instances. Every test instance is scored once per (seed, N, model).
#   lcurve.py <data.npz> <out.json> --seed S [--sizes 50,100,200,400,0] [--models table5,table4,shallow2,shallow3,large]
# Models (all start from the baseline order, score = -2*rank_log + learned residual; R=50; tasks < 200 bytes untouched):
#   table<d>  ONE oblivious tree of depth d = a 2^d-cell lookup table: d (feature, threshold) tests, structure picked greedily on the
#             first LambdaRank gradients, cell values then fit by 100 Newton steps of LambdaRank (lr 0.1, l2 10)
#   tablex<d> the same table, barred from splitting on rank_log / score_rel / score (added after the first table points: the plain
#             table spent its cells re-cutting rank_log)
#   shallow<d> 30 trees of depth d, lr 0.1
#   large     300 trees of depth 3, lr 0.03 (the shipped model's config)
import argparse, hashlib, json, os, sys, time
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore
from lambdamart import LambdaMART, make_bins, apply_bins, lambda_grads

ap = argparse.ArgumentParser()
ap.add_argument( "data" ); ap.add_argument( "out" )
ap.add_argument( "--seed", type=int, required=True )
ap.add_argument( "--sizes", default="50,100,200,400,0" )
ap.add_argument( "--models", default="table4,table5,shallow2,shallow3,large" )
ap.add_argument( "--train-data", default="" ); ap.add_argument( "--train-rows", default="" )   # train ONLY on this set (its repos in the
                                                                                                   # training folds); test on <data>'s held-out repos
ap.add_argument( "--train-both", action="store_true" )   # with --train-data: train on BOTH sets' training-fold repos (the shipped v2 recipe)
ap.add_argument( "--R", type=int, default=50 ); ap.add_argument( "--min-chars", type=int, default=200 )
a = ap.parse_args()

D = np.load( a.data )
X, y, qid, rank, gen = D["X"], D["y"].astype( np.int64 ), D["qid"], D["rank"], D["gen"]
path, name, canon = D["path"], D["name"], D["canon"]
names = list( D["feat_names"] ); meta = json.loads( str( D["meta"] ) )
src = np.zeros( len( meta ), dtype=np.int8 )                     # 0: scored (test) set; 1: train-only set
if a.train_data:
    D2 = np.load( a.train_data ); assert list( D2["feat_names"] ) == names
    meta2 = json.loads( str( D2["meta"] ) )
    X = np.concatenate( [ X, D2["X"] ] ); y = np.concatenate( [ y, D2["y"].astype( np.int64 ) ] ); qid = np.concatenate( [ qid, D2["qid"] + len( meta ) ] )
    rank = np.concatenate( [ rank, D2["rank"] ] ); gen = np.concatenate( [ gen, D2["gen"] ] )
    path = np.concatenate( [ path, D2["path"] ] ); name = np.concatenate( [ name, D2["name"] ] ); canon = np.concatenate( [ canon, D2["canon"] ] )
    src = np.r_[src, np.ones( len( meta2 ), dtype=np.int8 )]; meta = meta + meta2
    lbscore.row_by(); lbscore._row_by.update( { r["instance_id"]: r for r in json.load( open( a.train_rows ) ) } )
INIT_F, INIT_W = names.index( "rank_log" ), -2.0
GAINS = np.array( ( 0.0, 1.0, 3.0 ) ); TRUNC = 30
inset = ( ( gen & 1 ) == 1 ) & ( rank <= a.R )
qlen = np.array( [ len( " ".join( lbscore.row_by()[m["iid"]].get( "problem_statement", "" ).split() )[:1200] ) for m in meta ] )
eligible = qlen >= a.min_chars
inset &= eligible[qid]
Q = len( meta )
testq = [ qi for qi in range( Q ) if src[qi] == 0 ]
QT = len( testq )
qfold = np.array( [ hashlib.sha256( ( f"ltr-cv-s{a.seed}\0" + m["repo"] ).encode() ).digest()[0] % 5 for m in meta ] )

def groups( rows ):
    q = qid[rows]
    qs = np.r_[0, np.nonzero( np.diff( q ) )[0] + 1]; qe = np.r_[qs[1:], len( q )]
    return qs, qe

ORDER_FEATS = { names.index( f ) for f in ( "rank_log", "score_rel", "score" ) }   # the baseline order itself (already in the start score)
def fit_table( Xt, yt, rows, depth, iters=100, lr=0.1, l2=10.0, exclude=() ):
    qs, qe = groups( rows )
    cuts = make_bins( Xt ); B = apply_bins( Xt, cuts )
    s = INIT_W * Xt[:, INIT_F].astype( np.float64 )
    g, h = lambda_grads( s, yt, qs, qe, GAINS, TRUNC ); h = np.maximum( h, 1e-9 )
    n, F = Xt.shape
    cell = np.zeros( n, dtype=np.int64 ); feats, thrs = [], []
    for lv in range( depth ):
        nc = 1 << lv
        best = ( -np.inf, None, None )
        for f in range( F ):
            if len( cuts[f] ) == 0 or f in exclude: continue
            key = cell * 256 + B[:, f]
            G = np.bincount( key, weights=g, minlength=nc * 256 ).reshape( nc, 256 )
            H = np.bincount( key, weights=h, minlength=nc * 256 ).reshape( nc, 256 )
            cg = np.cumsum( G, axis=1 )[:, :len( cuts[f] )]; chh = np.cumsum( H, axis=1 )[:, :len( cuts[f] )]
            Gt = G.sum( axis=1 )[:, None]; Ht = H.sum( axis=1 )[:, None]
            gain = ( cg ** 2 / ( chh + l2 ) + ( Gt - cg ) ** 2 / ( Ht - chh + l2 ) - Gt ** 2 / ( Ht + l2 ) ).sum( axis=0 )
            b = int( np.argmax( gain ) )
            if gain[b] > best[0]: best = ( gain[b], f, b )
        _, f, b = best
        feats.append( int( f ) ); thrs.append( float( cuts[f][b] ) )
        cell |= ( B[:, f] > b ).astype( np.int64 ) << lv
    vals = np.zeros( 1 << depth )
    for _ in range( iters ):
        g, h = lambda_grads( s, yt, qs, qe, GAINS, TRUNC ); h = np.maximum( h, 1e-9 )
        Gc = np.bincount( cell, weights=g, minlength=1 << depth ); Hc = np.bincount( cell, weights=h, minlength=1 << depth )
        step = lr * ( -Gc / ( Hc + l2 ) )
        vals += step; s = s + step[cell]
    return dict( feats=feats, thrs=thrs, vals=vals )

def predict_table( T, Xs ):
    cell = np.zeros( len( Xs ), dtype=np.int64 )
    for lv, ( f, t ) in enumerate( zip( T["feats"], T["thrs"] ) ):
        cell |= ( Xs[:, f] > np.float32( t ) ).astype( np.int64 ) << lv
    return INIT_W * Xs[:, INIT_F].astype( np.float64 ) + T["vals"][cell]

def fit_predict( model, tr, te ):
    Xt, yt = X[tr], y[tr]
    if model.startswith( "table" ):
        # tablex<d>: the same table, barred from splitting on the baseline-order features (it can only add evidence on top of the order)
        x = model.startswith( "tablex" ); d = int( model[6:] if x else model[5:] )
        T = fit_table( Xt, yt, tr, d, exclude=ORDER_FEATS if x else () )
        return predict_table( T, X[te] ), dict( cells=1 << d, feats=[ names[f] for f in T["feats"] ], thrs=T["thrs"] )
    if model.startswith( "shallow" ):
        m = LambdaMART( n_trees=30, max_depth=int( model[7:] ), lr=0.1, min_leaf=50, init_feature=INIT_F, init_weight=INIT_W )
    else:
        m = LambdaMART( n_trees=300, max_depth=3, lr=0.03, min_leaf=50, init_feature=INIT_F, init_weight=INIT_W )
    m.fit( Xt, yt, qid[tr] )
    return m.predict( X[te] ), dict( leaves=sum( len( t.leaf ) for t in m.trees ) )

def score_q( qi, pred ):
    idx = np.nonzero( qid == qi )[0]
    s = idx[inset[idx]]; o = idx[~inset[idx]]
    s = s[np.lexsort( ( rank[s], -pred[s] ) )] if pred is not None else s[np.argsort( rank[s], kind="stable" )]
    o = o[np.argsort( rank[o], kind="stable" )]
    o = o[( gen[o] & 1 ) == 1]
    order = np.r_[s, o]
    m = meta[qi]; bc = m["bcount"]
    fr = lbscore.file_ranks( [ str( path[i] ) for i in order[:200] ], m["primary"], lambda b: bc.get( b, 0 ) == 1 )
    top = [ ( str( path[i] ), str( name[i] ), str( canon[i] ) ) for i in order[:50] ]
    return lbscore.score_rows( m["iid"], top, fr )

METS = ( "file@1", "file@5", "file@10", "fn@5", "fn@10", "module@10" )
base = { meta[qi]["iid"]: score_q( qi, None ) for qi in testq }
out = dict( seed=a.seed, train_data=a.train_data, base={ k: 100.0 * sum( base[i][k] for i in base ) / QT for k in METS }, runs=[] )
rng = np.random.default_rng( 1000 + a.seed )
t0 = time.time()
for N in [ int( v ) for v in a.sizes.split( "," ) ]:
    for model in a.models.split( "," ):
        pred = np.zeros( len( y ) ); info = []; ntrain = []
        for k in range( 5 ):
            pool = np.nonzero( ( qfold != k ) & eligible & ( ( src >= 0 ) if a.train_both else ( src == ( 1 if a.train_data else 0 ) ) ) )[0]
            pick = pool if N == 0 or N >= len( pool ) else np.sort( np.random.default_rng( [ a.seed, N, k ] ).choice( pool, N, replace=False ) )
            ntrain.append( len( pick ) )
            tr = np.nonzero( np.isin( qid, pick ) & inset )[0]
            te = np.nonzero( ( qfold[qid] == k ) & ( src[qid] == 0 ) )[0]
            p, inf = fit_predict( model, tr, te ); pred[te] = p; info.append( inf )
        cand = {}
        for qi in testq:
            cand[meta[qi]["iid"]] = score_q( qi, pred if eligible[qi] else None )
        res = { k: 100.0 * sum( cand[i][k] for i in cand ) / QT for k in METS }
        out["runs"].append( dict( N=N, ntrain=ntrain, model=model, metrics=res, info=info,
                                  per={ i: { k: cand[i][k] for k in ( "file@10", "fn@10", "file@1", "fn@5" ) } for i in cand } ) )
        print( f"# seed {a.seed} N={N or 'all'} ({min( ntrain )}-{max( ntrain )}) {model}: " + " ".join( f"{k} {res[k] - out['base'][k]:+.2f}" for k in METS )
               + f"  {time.time() - t0:.0f}s", file=sys.stderr, flush=True )
        json.dump( out, open( a.out, "w" ) )
