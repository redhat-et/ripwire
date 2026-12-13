#!/usr/bin/env python3
# train_final.py — train the reranker on ALL rows of a build_dataset.py .npz with the hyper-parameters chosen by cv.py, and write
# model.json (trees + feature names + params + the data lock: sha256 of the .npz and of every dump file it was built from).
#   train_final.py <data.npz> <model.json> --R 50 --trees 300 --depth 3 --lr 0.03 --init rank_log:-2 [...cv.py's knobs]
import argparse, hashlib, json, os, sys
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
from lambdamart import LambdaMART

ap = argparse.ArgumentParser()
ap.add_argument( "data" ); ap.add_argument( "out" )
ap.add_argument( "--R", type=int, default=50 ); ap.add_argument( "--trees", type=int, default=300 ); ap.add_argument( "--depth", type=int, default=3 )
ap.add_argument( "--lr", type=float, default=0.03 ); ap.add_argument( "--min-leaf", type=int, default=50 ); ap.add_argument( "--l2", type=float, default=1.0 )
ap.add_argument( "--trunc", type=int, default=30 ); ap.add_argument( "--gains", default="0,1,3" ); ap.add_argument( "--init", default="rank_log:-2" )
ap.add_argument( "--note", default="" )
ap.add_argument( "--min-chars", type=int, default=0 )
ap.add_argument( "--extra-data", default="" ); ap.add_argument( "--extra-rows", default="" )   # a second .npz (same schema) + its rows json
a = ap.parse_args()

D = np.load( a.data )
X, y, qid, rank, gen = D["X"], D["y"].astype( np.int64 ), D["qid"], D["rank"], D["gen"]
names = [ str( n ) for n in D["feat_names"] ]
import lbscore
meta = json.loads( str( D["meta"] ) )
if a.extra_data:
    D2 = np.load( a.extra_data ); assert [ str( n ) for n in D2["feat_names"] ] == names
    X = np.concatenate( [ X, D2["X"] ] ); y = np.concatenate( [ y, D2["y"].astype( np.int64 ) ] ); qid = np.concatenate( [ qid, D2["qid"] + len( meta ) ] )
    rank = np.concatenate( [ rank, D2["rank"] ] ); gen = np.concatenate( [ gen, D2["gen"] ] )
    meta = meta + json.loads( str( D2["meta"] ) )
    lbscore.row_by(); lbscore._row_by.update( { r["instance_id"]: r for r in json.load( open( a.extra_rows ) ) } )
inset = ( ( gen & 1 ) == 1 ) & ( rank <= a.R )
qlen = np.array( [ len( " ".join( lbscore.row_by()[m["iid"]].get( "problem_statement", "" ).split() )[:1200] ) for m in meta ] )
inset &= ( qlen >= a.min_chars )[qid]
init_f, init_w = None, 0.0
if a.init:
    f_, w_ = a.init.split( ":" ); init_f, init_w = names.index( f_ ), float( w_ )
m = LambdaMART( n_trees=a.trees, max_depth=a.depth, lr=a.lr, min_leaf=a.min_leaf, l2=a.l2, trunc=a.trunc,
                gains=tuple( float( v ) for v in a.gains.split( "," ) ), init_feature=init_f, init_weight=init_w ).fit( X[inset], y[inset], qid[inset] )
# the residual init is a linear term in one feature: fold it into the table as a leading "tree" is not possible, so it rides as
# (init_feature, init_weight) in params and the C++ side adds it in the same fixed point (gen_header.py)
sha = hashlib.sha256( open( a.data, "rb" ).read() ).hexdigest()
if a.extra_data: sha = sha + "+" + hashlib.sha256( open( a.extra_data, "rb" ).read() ).hexdigest()
out = dict( feature_names=names, params=dict( R=a.R, trees=a.trees, depth=a.depth, lr=a.lr, min_leaf=a.min_leaf, l2=a.l2, trunc=a.trunc, gains=a.gains,
                                               init=a.init, min_chars=a.min_chars, init_feature=init_f, init_weight=init_w ),
            trees=[ dict( feature=t.feature, threshold=t.threshold, left=t.left, right=t.right, leaf=t.leaf ) for t in m.trees ],
            data_sha256=sha, n_queries=int( len( np.unique( qid[inset] ) ) ), n_rows=int( inset.sum() ),
            train_note=a.note or f"Loc-Bench V1 560 (all, dev set), R={a.R}, sha256 {sha[:16]} of the .npz" )
json.dump( out, open( a.out, "w" ) )
# self-check: the json trees reproduce the in-memory model on the training rows (float32 thresholds round-trip exactly)
from lambdamart import Tree
s1 = m.predict( X[inset] )
s2 = init_w * X[inset][:, init_f].astype( np.float64 ) if init_f is not None else np.zeros( inset.sum() )
for t in out["trees"]:
    tr = Tree(); tr.feature, tr.threshold, tr.left, tr.right, tr.leaf = t["feature"], t["threshold"], t["left"], t["right"], t["leaf"]
    s2 = s2 + tr.predict( X[inset] )
assert np.allclose( s1, s2 ), "json round trip"
print( f"wrote {a.out}: {len( m.trees )} trees, {out['n_rows']} rows, {out['n_queries']} queries" )
