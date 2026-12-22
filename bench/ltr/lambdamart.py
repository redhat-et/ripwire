#!/usr/bin/env python3
# lambdamart.py — a hand-rolled, deterministic LambdaMART (LambdaRank gradients + histogram gradient-boosted regression trees) in numpy.
# No third-party learner. Deterministic: no RNG unless feature_fraction < 1 (then a seeded numpy Generator).
#
# Trees are stored as flat arrays a C++ table can hold verbatim: internal node k has feature[k], threshold[k] (an OBSERVED float32
# value; go left iff x <= threshold, exact in float32 on both sides), left[k], right[k]; a negative child -1-L names leaf L.
import numpy as np

def make_bins( X, max_bins=255 ):
    # per feature: the sorted distinct float32 cut values (observed values), at most max_bins-1 cuts at quantiles. A nan (a missing value)
    # takes no part in the cuts; apply_bins puts it past the last cut, so every split sends it right, as the walk does (nan <= t is false).
    # Without a nan the cuts are the same as before.
    cuts = []
    for f in range( X.shape[1] ):
        x = X[:, f]
        x = x[~np.isnan( x )]
        v = np.unique( x )
        if len( v ) <= 1: cuts.append( np.array( [], dtype=np.float32 ) ); continue
        if len( v ) - 1 <= max_bins - 1:
            c = v[:-1]
        else:
            q = np.quantile( x, np.linspace( 0, 1, max_bins + 1 )[1:-1], method="inverted_cdf" ).astype( np.float32 )
            c = np.unique( q )
            c = c[c < v[-1]]
        cuts.append( c.astype( np.float32 ) )
    return cuts

def apply_bins( X, cuts ):
    B = np.empty( X.shape, dtype=np.uint8 )
    for f, c in enumerate( cuts ):
        B[:, f] = np.searchsorted( c, X[:, f], side="left" )      # bin b: x <= c[b] (and > c[b-1])
    return B

class Tree:
    def __init__( self ):
        self.feature, self.threshold, self.left, self.right, self.leaf = [], [], [], [], []
    def predict( self, X ):
        out = np.empty( len( X ), dtype=np.float64 )
        if not self.feature:
            out[:] = self.leaf[0]; return out
        node = np.zeros( len( X ), dtype=np.int64 )
        active = np.ones( len( X ), dtype=bool )
        res = np.full( len( X ), -1, dtype=np.int64 )
        feat = np.array( self.feature ); thr = np.array( self.threshold, dtype=np.float32 )
        L = np.array( self.left ); R = np.array( self.right )
        while active.any():
            idx = np.nonzero( active )[0]; k = node[idx]
            go_left = X[idx, feat[k]] <= thr[k]
            nxt = np.where( go_left, L[k], R[k] )
            leafm = nxt < 0
            res[idx[leafm]] = -1 - nxt[leafm]
            node[idx[~leafm]] = nxt[~leafm]
            active[idx[leafm]] = False
        return np.array( self.leaf )[res]

def fit_tree( B, cuts, g, h, max_depth, min_leaf, l2, min_gain, feats_allowed ):
    # level-wise growth with histogram subtraction; returns Tree and the leaf index of every row
    n, F = B.shape
    nb = 256
    offs = ( np.arange( F, dtype=np.int64 ) * nb )[None, :]
    flatB = B.astype( np.int64 ) + offs                     # (n, F) global bin ids
    t = Tree()
    rows_of = { 0: np.arange( n ) }                         # pending node id -> rows
    hist_of = {}
    def hist( rows ):
        fb = flatB[rows].ravel()
        G = np.bincount( fb, weights=np.repeat( g[rows], F ), minlength=F * nb ).reshape( F, nb )
        H = np.bincount( fb, weights=np.repeat( h[rows], F ), minlength=F * nb ).reshape( F, nb )
        C = np.bincount( fb, minlength=F * nb ).reshape( F, nb )
        return G, H, C
    # node bookkeeping: internal nodes appended to t.feature...; we build with placeholders
    leaf_rows = []
    frontier = [ ( 0, np.arange( n ), None, 0 ) ]           # (slot, rows, hist, depth); slot = internal index or -1-leaf placeholder
    # we allocate nodes lazily: an internal node's children are resolved after splitting
    pending = []
    def new_leaf( rows ):
        G, Hs = g[rows].sum(), h[rows].sum()
        t.leaf.append( -G / ( Hs + l2 ) ); leaf_rows.append( rows )
        return -len( t.leaf )                               # = -1 - (index)
    def try_split( rows, H3 ):
        G, Hh, C = H3
        Gt, Ht = g[rows].sum(), h[rows].sum()
        cg = np.cumsum( G, axis=1 ); ch = np.cumsum( Hh, axis=1 ); cc = np.cumsum( C, axis=1 )
        gl, hl, cl = cg[:, :-1], ch[:, :-1], cc[:, :-1]
        gr, hr, cr = Gt - gl, Ht - hl, len( rows ) - cl
        gain = gl * gl / ( hl + l2 ) + gr * gr / ( hr + l2 ) - Gt * Gt / ( Ht + l2 )
        ok = ( cl >= min_leaf ) & ( cr >= min_leaf )
        ok &= ~np.isin( np.arange( F ), feats_allowed, invert=True )[:, None]
        # a split at bin b means threshold cuts[f][b]; only bins that have a cut
        ncut = np.array( [ len( c ) for c in cuts ] )
        ok &= np.arange( nb - 1 )[None, :] < ncut[:, None]
        gain = np.where( ok, gain, -np.inf )
        k = int( np.argmax( gain ) )                        # ties: lowest (feature, bin) — deterministic
        f, b = divmod( k, nb - 1 )
        if not np.isfinite( gain[f, b] ) or gain[f, b] <= min_gain: return None
        return f, b, gain[f, b]
    def build( rows, H3, depth ):
        if depth >= max_depth or len( rows ) < 2 * min_leaf: return new_leaf( rows )
        if H3 is None: H3 = hist( rows )
        s = try_split( rows, H3 )
        if s is None: return new_leaf( rows )
        f, b, _ = s
        me = len( t.feature )
        t.feature.append( int( f ) ); t.threshold.append( float( cuts[f][b] ) ); t.left.append( 0 ); t.right.append( 0 )
        goleft = B[rows, f] <= b
        lr, rr = rows[goleft], rows[~goleft]
        # histogram subtraction: build the smaller child, derive the larger
        if len( lr ) <= len( rr ):
            hl_ = hist( lr ); hr_ = tuple( a - c for a, c in zip( H3, hl_ ) )
        else:
            hr_ = hist( rr ); hl_ = tuple( a - c for a, c in zip( H3, hr_ ) )
        t.left[me] = build( lr, hl_, depth + 1 )
        t.right[me] = build( rr, hr_, depth + 1 )
        return me
    root = build( np.arange( n ), None, 0 )
    if root < 0 and not t.feature:
        pass                                                # a single leaf: predict() handles it
    leaf_of = np.empty( n, dtype=np.int64 )
    for L, rows in enumerate( leaf_rows ): leaf_of[rows] = L
    return t, leaf_of

def lambda_grads( s, y, qstart, qend, gains, trunc, sigma=1.0 ):
    # LambdaRank gradients/hessians for NDCG, pairs (i, j) with y_i > y_j where min(rank_i, rank_j) < trunc
    g = np.zeros_like( s ); h = np.zeros_like( s )
    for a, b in zip( qstart, qend ):
        ys = y[a:b]
        if ys.max() == 0: continue
        ss = s[a:b]
        order = np.lexsort( ( np.arange( b - a ), -ss ) )
        rank = np.empty( b - a, dtype=np.int64 ); rank[order] = np.arange( b - a )
        gain = gains[ys]
        ideal = np.sort( gain )[::-1][:trunc]
        idcg = ( ideal / np.log2( np.arange( 2, len( ideal ) + 2 ) ) ).sum()
        if idcg <= 0: continue
        disc = 1.0 / np.log2( rank + 2.0 )
        hi = np.nonzero( ys > 0 )[0]
        for lv in np.unique( ys[hi] ):
            I = np.nonzero( ys == lv )[0]
            J = np.nonzero( ys < lv )[0]
            # truncation: keep pairs where either side ranks within trunc
            Jm = J[ rank[J] < trunc ] if len( J ) > 4096 else J
            for Jset in ( Jm, ):
                if len( Jset ) == 0: continue
                di = disc[I][:, None]; dj = disc[Jset][None, :]
                keep = ( rank[I][:, None] < trunc ) | ( rank[Jset][None, :] < trunc )
                dndcg = np.abs( ( gain[I][:, None] - gain[Jset][None, :] ) * ( di - dj ) ) / idcg
                dndcg = np.where( keep, dndcg, 0.0 )
                sd = ss[I][:, None] - ss[Jset][None, :]
                rho = 1.0 / ( 1.0 + np.exp( np.clip( sigma * sd, -50, 50 ) ) )
                lam = sigma * dndcg * rho
                hes = sigma * sigma * dndcg * rho * ( 1 - rho )
                np.add.at( g, a + I, -lam.sum( axis=1 ) ); np.add.at( g, a + Jset, lam.sum( axis=0 ) )
                np.add.at( h, a + I, hes.sum( axis=1 ) ); np.add.at( h, a + Jset, hes.sum( axis=0 ) )
            # pairs against low-ranked negatives beyond the cut: both outside trunc -> zero delta under truncation
    return g, h

class LambdaMART:
    def __init__( self, n_trees=200, max_depth=5, lr=0.1, min_leaf=50, l2=1.0, min_gain=0.0, trunc=30, gains=( 0.0, 1.0, 3.0 ),
                  feature_fraction=1.0, seed=20261212, init_feature=None, init_weight=0.0 ):
        self.__dict__.update( locals() ); del self.__dict__["self"]
        self.trees = []
    def _base( self, X ):
        if self.init_feature is None: return np.zeros( len( X ) )
        return self.init_weight * X[:, self.init_feature].astype( np.float64 )
    def fit( self, X, y, qid, log=None ):
        order = np.argsort( qid, kind="stable" )
        assert ( order == np.arange( len( qid ) ) ).all(), "rows must be grouped by qid"
        qs = np.r_[0, np.nonzero( np.diff( qid ) )[0] + 1]; qe = np.r_[qs[1:], len( qid )]
        self.cuts = make_bins( X )
        B = apply_bins( X, self.cuts )
        s = self._base( X )
        gains = np.array( self.gains )
        rng = np.random.default_rng( self.seed )
        F = X.shape[1]
        for t in range( self.n_trees ):
            g, h = lambda_grads( s, y.astype( np.int64 ), qs, qe, gains, self.trunc )
            h = np.maximum( h, 1e-9 )
            fa = np.arange( F ) if self.feature_fraction >= 1.0 else np.sort( rng.choice( F, max( 1, int( F * self.feature_fraction ) ), replace=False ) )
            tree, leaf_of = fit_tree( B, self.cuts, g, h, self.max_depth, self.min_leaf, self.l2, self.min_gain, fa )
            tree.leaf = [ self.lr * v for v in tree.leaf ]
            s = s + np.array( tree.leaf )[leaf_of]
            self.trees.append( tree )
            if log is not None and ( t + 1 ) % 25 == 0: log( t + 1, s )
        return self
    def predict( self, X, n_trees=None ):
        s = self._base( X )
        for tr in self.trees[: n_trees or len( self.trees )]: s = s + tr.predict( X )
        return s
