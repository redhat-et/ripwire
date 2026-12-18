#!/usr/bin/env python3
# ltr_eval.py — offline replay of the first-pass rerank (src/forltrrerank.h) and its metrics.
#   rerank      at a task of 200+ bytes, the head (the first R rows of positive score, in rank order) is re-sorted by the model's score,
#               ties by head position; every other row keeps its place. Shorter tasks are left alone.
#   predict     a model.json (train_final.py / ltr_train.py) in the binary's own fixed point: start llround(f[init] * init_weight * 2^20),
#               each leaf round-half-even(v * 2^20), int64 sums in tree order, x <= float32 threshold goes left (gen_header.py's tables)
#   metrics     fn@1/5/10      LocAgent-exact: min(k, |gold|) gold functions within the first k distinct ids of the top 50 rows
#               file@10        min(10, |gold files|) gold files within the first 10 distinct paths of the top 200 rows
#               complete@K     every gold function within the first K rows (K = 50, 100, 200): what a later pass that reads K rows can see
#               block          every gold function in stage 2's neighbourhood: the first 20 rows, or any row of the first 5 distinct files
#                              (bench/stage2/pooled/ceiling.py's block, here after the first pass instead of before stage 2)
# A gold function found nowhere in the pool counts as missed by every metric; one past the 200 kept rows keeps its pool position.
import os, sys, json, struct, math
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "stage2", "pooled" ) )
from pool_eval import la_hit

MIN_CHARS = 200
SHIFT = 20
KS = ( 50, 100, 200 )
METRICS = ( "fn@1", "fn@5", "fn@10", "file@10", "complete@50", "complete@100", "complete@200", "block" )

def load_model( p ):
    """model.json -> fixed-point arrays (one flat node table, gen_header.py's layout)"""
    m = json.load( open( p ) )
    feat, thr, left, right, leaf, roots = [], [], [], [], [], []
    for t in m["trees"]:
        bn, bl = len( feat ), len( leaf )
        roots.append( bn if t["feature"] else -1 - bl )
        for k in range( len( t["feature"] ) ):
            feat.append( t["feature"][k] )
            thr.append( struct.unpack( "<f", struct.pack( "<f", t["threshold"][k] ) )[0] )
            left.append( bn + t["left"][k] if t["left"][k] >= 0 else -1 - ( bl + ( -1 - t["left"][k] ) ) )
            right.append( bn + t["right"][k] if t["right"][k] >= 0 else -1 - ( bl + ( -1 - t["right"][k] ) ) )
        leaf += [ int( round( v * ( 1 << SHIFT ) ) ) for v in t["leaf"] ]
    P = m["params"]
    return dict( R=int( P["R"] ), init_feature=P.get( "init_feature" ), init_fixed=float( P.get( "init_weight", 0.0 ) ) * ( 1 << SHIFT ),
                 feat=np.array( feat, dtype=np.int64 ), thr=np.array( thr, dtype=np.float32 ), left=np.array( left, dtype=np.int64 ),
                 right=np.array( right, dtype=np.int64 ), leaf=np.array( leaf, dtype=np.int64 ), roots=roots, n_trees=len( m["trees"] ) )

def llround( x ):
    """std::llround: to nearest, ties away from zero (Python's round is ties-to-even); x - floor( x ) is exact for a double"""
    f = math.floor( x ); d = x - f
    return int( f ) + ( 1 if d > 0.5 or ( d == 0.5 and x > 0 ) else 0 )

def predict( M, X ):
    """int64 scores of the rows X, as the binary's ltrPredict computes them"""
    out = np.zeros( len( X ), dtype=np.int64 )
    if M["init_feature"] is not None:
        out += np.array( [ llround( float( np.float64( v ) * M["init_fixed"] ) ) for v in X[:, M["init_feature"]] ], dtype=np.int64 )
    for r in M["roots"]:
        k = np.full( len( X ), r, dtype=np.int64 )
        while ( k >= 0 ).any():
            a = k >= 0; kk = k[a]
            k[a] = np.where( X[a, M["feat"][kk]] <= M["thr"][kk], M["left"][kk], M["right"][kk] )
        out += M["leaf"][-1 - k]
    return out

def head_of( inst, R ):
    """the row indices the rerank may move: the first R head rows (positive score), in rank order"""
    return np.flatnonzero( inst["head"] )[:R]

def rerank( inst, sc, R ):
    """the kept rows' order after the first pass; sc: a score per kept row (None = the pass is off)"""
    order = np.arange( len( inst["y"] ) )
    if sc is None or inst["chars"] < MIN_CHARS: return order
    h = head_of( inst, R )
    order[h] = h[sorted( range( len( h ) ), key=lambda a: ( -sc[h[a]], a ) )]
    return order

def metrics( inst, order ):
    mid, path, gfn, gfile = inst["mid"], inst["path"], inst["gfn"], inst["gfile"]
    pf = []
    for r in order[:50]:
        if mid[r] not in pf: pf.append( mid[r] )
    files = []
    for r in order:
        if path[r] not in files: files.append( path[r] )
    out = { f"fn@{k}": la_hit( pf, gfn, k ) for k in ( 1, 5, 10 ) }
    out["file@10"] = la_hit( files, gfile, 10 )
    if not gfn:
        out.update( { f"complete@{K}": None for K in KS } ); out["block"] = None
        return out
    where = {}                                   # each gold function's position after the pass (first row that carries it)
    for pos, r in enumerate( order ):
        if mid[r] in inst["gold_at"] and mid[r] not in where: where[mid[r]] = pos
    for g, at in inst["gold_at"].items():
        if g not in where: where[g] = at          # past the kept rows: its pool position (the pass never reaches it)
    for K in KS:
        out[f"complete@{K}"] = all( g in where and where[g] < K for g in gfn )
    top5 = set( files[:5] )
    out["block"] = all( g in where and ( where[g] < 20 or g.split( ":", 1 )[0] in top5 ) for g in gfn )
    return out
