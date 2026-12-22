#!/usr/bin/env python3
# pool_eval.py — offline replay of stage 2's PROMOTE-ONLY placement (bench/learned/replay/s2sim.py's "none" variant: the lead is the
# table's top HEAD rows of the neighbourhood, then the head rows they displaced, then the rest of the pre-stage order) plus
# LocAgent-exact metrics and the house paired repo-clustered bootstrap (B = 2000, seed 20261210, bench/learned/eval/compare.py).
#   fn@k        min(k, |gold|) gold functions within the first k distinct path:qual of the top 50 rows
#   complete@10 every gold function within the first 10 distinct path:qual (strict; equals fn@10 when |gold| <= 10)
#   file@10     min(10, |gold files|) gold files within the first 10 distinct paths of the top 200 rows
import struct, random
import collections
import numpy as np
from pool_data import qual

HEAD = 20
METRICS = ( "file@10", "fn@1", "fn@5", "fn@10", "complete@10" )

def load_trees( p, schema="ripwire.stage2_trees/v1", start=False ):
    """a tree table; start=True also returns its start (IF, IW: every row begins at llround( X[IF] * IW )), which stage-2 tables never set
    (bench/stage2/pooled/topfile.py's chooser tables do)"""
    L = open( p ).read().split( "\n" )
    assert L[0] == schema, ( p, L[0] )
    F, S, IF, IW, T, N, NL = map( int, L[1].split() )
    roots = list( map( int, L[2].split() ) )
    nodes = [ list( map( int, L[3 + k].split() ) ) for k in range( N ) ]
    leaves = np.array( list( map( int, L[3 + N].split() ) ), dtype=np.int64 )
    feat = np.array( [ n[0] for n in nodes ], dtype=np.int64 )
    thr = np.array( [ struct.unpack( "<f", struct.pack( "<I", n[1] ) )[0] for n in nodes ], dtype=np.float32 )
    left = np.array( [ n[2] for n in nodes ], dtype=np.int64 ); right = np.array( [ n[3] for n in nodes ], dtype=np.int64 )
    assert IW == 0 or start
    return dict( F=F, feat=feat, thr=thr, left=left, right=right, leaves=leaves, roots=roots, **( dict( S=S, IF=IF, IW=IW ) if start else {} ) )

def predict_table( t, X ):
    out = np.zeros( len( X ), dtype=np.int64 )
    feat, thr, left, right, leaves = t["feat"], t["thr"], t["left"], t["right"], t["leaves"]
    for r in t["roots"]:
        k = np.full( len( X ), r, dtype=np.int64 )
        while ( k >= 0 ).any():
            a = k >= 0; kk = k[a]
            k[a] = np.where( X[a, feat[kk]] <= thr[kk], left[kk], right[kk] )
        out += leaves[-1 - k]
    return out

def place( inst, sc, PI ):
    """the answer rows after stage 2 with scores sc over inst's neighbourhood (PI = the 'place' column)"""
    base = inst["base"]
    if inst["X"] is None or sc is None: return base
    X, key = inst["X"], inst["key"]
    pl = [ int( v ) if v >= 0 else 10**9 for v in X[:, PI] ]
    srt = sorted( range( len( key ) ), key=lambda k: ( -sc[k], pl[k], k ) )
    H = inst.get( "head", HEAD )   # the block's headRows (RIPWIRE_STAGE2's second field): a re-dump with a wider block sets it per instance
    lead = srt[:H] + [ k for k in srt[H:] if pl[k] < H ]
    if "base_names" in inst: return place_by_name( base, inst["base_names"], key, lead )
    pos = { ( b[0], b[3] ): n for n, b in enumerate( base ) }
    rows = []
    for k in lead:
        p, l, n = key[k]
        j = pos.get( ( p, l ) )
        rows.append( base[j] if j is not None else ( p, n, n, l ) )
    seen = { ( r[0], r[3] ) for r in rows }
    return rows + [ b for b in base if ( b[0], b[3] ) not in seen ]

def place_by_name( base, names, key, lead ):
    """place()'s answer when the instance carries base_names (the name of each base row): a block row is matched to its base row by
    (path, line, name), each base row used once. The (path, line) match place() keeps for the older loaders conflates symbols that share
    a line (Ruby's attr_accessor x / x=, a Markdown file's line-1 rows): one row is placed twice and the others dropped. The binary
    keys by symbol: bench/ltr/pooled/redump_parity.py measured the difference, 2026-12-17."""
    pos = collections.defaultdict( list )
    for n, b in enumerate( base ): pos[( b[0], b[3], names[n] )].append( n )
    rows, used = [], set()
    for k in lead:
        p, l, nm = key[k]
        j = next( ( j for j in pos.get( ( p, l, nm ), () ) if j not in used ), None )
        if j is None: rows.append( ( p, nm, nm, l ) )
        else: used.add( j ); rows.append( base[j] )
    return rows + [ b for n, b in enumerate( base ) if n not in used ]

def la_hit( pred, gold, k ):
    if not gold: return None
    top = pred[:k]
    return sum( g in top for g in gold ) == min( k, len( gold ) )

def metrics( inst, rows ):
    gfn, gfile = inst["gfn"], inst["gfile"]
    pf = []
    for p, n, c, l in rows[:50]:
        q = p + ":" + qual( p, n, c )
        if q not in pf: pf.append( q )
    files = []
    for r in rows[:200]:
        if r[0] not in files: files.append( r[0] )
    out = { "file@10": la_hit( files, gfile, 10 ) }
    for k in ( 1, 5, 10 ): out[f"fn@{k}"] = la_hit( pf, gfn, k )
    out["complete@10"] = ( all( g in pf[:10] for g in gfn ) ) if gfn else None
    return out

def paired( B, C, repo_of, ids, nboot=2000, seed=20261210 ):
    """{metric: (n, base %, cand %, delta, lo, hi, won, lost)} over ids; B, C: iid -> metrics"""
    by = {}
    for i in ids: by.setdefault( repo_of[i], [] ).append( i )
    repos = sorted( by ); rnd = random.Random( seed )
    cnt = np.zeros( ( nboot, len( repos ) ) )            # the same repo draws as compare.py paired_ci, as per-repo multiplicities
    for t in range( nboot ):
        for _ in repos: cnt[t, rnd.randrange( len( repos ) )] += 1
    out = {}
    for m in ( B[ids[0]] if ids else {} ):   # the metrics the result rows carry, in their order (pool_eval's METRICS for stage 2)
        use = [ i for i in ids if B[i][m] is not None ]
        if not use: continue
        b = 100.0 * sum( B[i][m] for i in use ) / len( use ); c = 100.0 * sum( C[i][m] for i in use ) / len( use )
        nb = np.array( [ sum( 1 for i in by[r] if B[i][m] is not None ) for r in repos ], dtype=float )
        sb = np.array( [ sum( float( B[i][m] ) for i in by[r] if B[i][m] is not None ) for r in repos ] )
        sc = np.array( [ sum( float( C[i][m] ) for i in by[r] if B[i][m] is not None ) for r in repos ] )
        den = cnt @ nb; ok = den > 0
        vals = sorted( ( 100.0 * ( cnt @ sc - cnt @ sb )[ok] / den[ok] ).tolist() )
        won = sum( 1 for i in use if not B[i][m] and C[i][m] ); lost = sum( 1 for i in use if B[i][m] and not C[i][m] )
        out[m] = ( len( use ), b, c, c - b, vals[int( 0.025 * len( vals ) )], vals[int( 0.975 * len( vals ) ) - 1], won, lost )
    return out

def fmt( label, res, metrics=METRICS ):
    s = []
    for m in metrics:
        if m not in res: continue
        n, b, c, d, lo, hi, w, l = res[m]
        s.append( f"| {label} | {m} | {n} | {b:.1f} | {c:.1f} | {d:+.2f} | [{lo:+.2f}, {hi:+.2f}] | {w}/{l} |" )
    return "\n".join( s )
