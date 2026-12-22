#!/usr/bin/env python3
# pool_fit.py — the pooled stage-2 learner: bench/ltr/lambdamart.py's LambdaMART loop with per-query weights on the gradients (each
# language weighted equally by default) and the training matrix of a list of instances; the table goes out through ../stage2table.py.
import os, sys, gc, collections, dataclasses
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "ltr" ) )
from lambdamart import LambdaMART, make_bins, apply_bins, fit_tree, lambda_grads
import pool_feats
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )
from stage2table import write_table

def mat( inst, extra ):
    if "_M" in inst: return inst["_M"]   # built once at load by a caller that then drops the inputs (train_pool.py)
    return inst["X"] if not extra else np.concatenate( [ inst["X"], pool_feats.columns( inst, extra ) ], axis=1 ).astype( np.float32 )

def query_weights( train, langw="equal", pyw=1.0 ):
    nq = collections.Counter( i["lang"] for i in train )
    if langw == "equal":
        per = len( train ) / len( nq )
        return np.array( [ per / nq[i["lang"]] * ( pyw if i["lang"] == "python" else 1.0 ) for i in train ] ), nq
    return np.array( [ pyw if i["lang"] == "python" else 1.0 for i in train ] ), nq

@dataclasses.dataclass( frozen=True )
class FitCfg:
    """the learner's settings; ff < 1: each tree sees a seeded random ff share of the features (lambdamart.py's feature_fraction rule)"""
    depth: int = 3
    lr: float = 0.1
    minleaf: int = 50
    langw: str = "equal"
    pyw: float = 1.0
    ff: float = 1.0
    seed: int = 20261212
    gains: tuple = ( 0.0, 1.0 )          # by label: stage 2's labels are 0/1; the LTR's graded 0/1/2 use (0, 1, 3)
    trunc: int = 30
    init_feature: int | None = None      # the residual start: every row begins at init_weight * X[:, init_feature] (the LTR's rank_log x -2)
    init_weight: float = 0.0

def release_caches( insts ):
    """drop what pool_feats rebuilds on demand (each instance's feature cache, the spans) once a matrix holds the columns"""
    for i in insts: i.pop( "_fc", None )
    pool_feats.clear_side()

def fit( train, extra, trees, cfg=FitCfg(), on_tree=None ):
    """train: instances with X and a gold row; on_tree(t, tree) after each tree (a true return stops the fit there).
    -> (LambdaMART, per-language query counts). Memory: the feature caches are released once the training matrix is built, and the
    garbage each tree leaves in reference cycles is collected after it (the loaded instances are frozen first, so that is cheap);
    neither changes the trees."""
    X = np.concatenate( [ mat( i, extra ) for i in train ] ); y = np.concatenate( [ i["y"] for i in train ] ).astype( np.int64 )
    release_caches( train ); gc.collect(); gc.freeze()
    qlen = np.array( [ len( i["y"] ) for i in train ] ); qs = np.r_[0, np.cumsum( qlen )[:-1]]; qe = qs + qlen
    qw, nq = query_weights( train, cfg.langw, cfg.pyw ); w = np.repeat( qw, qlen )
    m = LambdaMART( n_trees=trees, max_depth=cfg.depth, lr=cfg.lr, min_leaf=cfg.minleaf, gains=cfg.gains, trunc=cfg.trunc,
                    init_feature=cfg.init_feature, init_weight=cfg.init_weight )
    m.cuts = make_bins( X ); Bn = apply_bins( X, m.cuts ); s = m._base( X ); del X
    gains = np.array( m.gains ); F = Bn.shape[1]; fa = np.arange( F ); rng = np.random.default_rng( cfg.seed )
    for t in range( trees ):
        if cfg.ff < 1.0: fa = np.sort( rng.choice( F, max( 1, int( F * cfg.ff ) ), replace=False ) )
        g, h = lambda_grads( s, y, qs, qe, gains, m.trunc )
        g = g * w; h = np.maximum( h * w, 1e-9 )
        tree, leaf_of = fit_tree( Bn, m.cuts, g, h, m.max_depth, m.min_leaf, m.l2, m.min_gain, fa )
        tree.leaf = [ cfg.lr * v for v in tree.leaf ]
        s = s + np.array( tree.leaf )[leaf_of]
        m.trees.append( tree )
        stop = on_tree is not None and on_tree( t, tree )
        gc.collect()
        if stop: break
    gc.unfreeze()
    return m, nq
