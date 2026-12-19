#!/usr/bin/env python3
# ltr_moves.py — WHY a wider first-pass head moves the top 10: table A (e.g. R = 50) against table B (e.g. R = 200), per language, on one
# split. Per issue, the first 10 distinct ids of each order (ltr_eval's fn@10 list); then, over the gold functions:
#   gold in       in B's top 10, not in A's      split by the pre-rerank rank of the row that carries it: 1..RA or RA+1..RB (only a
#                                                head as wide as B's could lift it)
#   gold out      in A's top 10, not in B's
#   deep rows     B's top-10 ids whose row was ranked past RA before the pass (gold or not): what the wider head brought up
#   deep non-gold the deep rows that are not gold (each takes a top-10 slot)
# and fn@10 for both (issues with a gold function). Mined languages only: Python has no held-out dump, and its tune set trained both
# tables (ltr_cv.py measures Python on refits).
#   ltr_moves.py SPLIT A.json B.json [--langs=...]
import sys, collections
import ltr_data
from ltr_eval import load_model, predict, rerank

if __name__ == "__main__":
    ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
    OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
    SPLIT, A, B = ARGS[0], load_model( ARGS[1] ), load_model( ARGS[2] )
    USE = OPT.get( "langs", ",".join( ltr_data.LANGS ) ).split( "," )

def top10( inst, order ):
    """the first 10 distinct ids, each with the pre-rerank rank of the row that first carried it"""
    out = {}
    for r in order[:50]:
        if inst["mid"][r] not in out: out[inst["mid"][r]] = int( inst["rank"][r] )
        if len( out ) == 10: break
    return out

def count( c, inst, oa, ob, RA ):
    """add one issue's moves between order oa (table A, head RA) and order ob to counter c"""
    if not inst["gfn"]: return
    ta, tb = top10( inst, oa ), top10( inst, ob )
    g = set( inst["gfn"] )
    c["issues"] += 1
    c["fn10_A"] += sum( x in ta for x in g ) == min( 10, len( g ) ); c["fn10_B"] += sum( x in tb for x in g ) == min( 10, len( g ) )
    for x in g:
        if x in tb and x not in ta: c["in_shallow" if tb[x] <= RA else "in_deep"] += 1
        if x in ta and x not in tb: c["out"] += 1
    deep = [ x for x, rk in tb.items() if rk > RA ]
    c["deep_rows"] += len( deep ); c["deep_nongold"] += sum( 1 for x in deep if x not in g )
    c["issues_with_deep"] += bool( deep )

def row( label, c, RA, RB ):
    n = max( c["issues"], 1 )
    return ( f"| {label} | {c['issues']} | {100.0 * c['fn10_A'] / n:.1f} | {100.0 * c['fn10_B'] / n:.1f} | {c['in_shallow']} | {c['in_deep']} | {c['out']} "
             f"| {c['deep_rows'] / n:.2f} | {c['deep_nongold'] / n:.2f} | {100.0 * c['issues_with_deep'] / n:.0f}% |" )

def header( RA, RB ):
    return ( f"| language | issues | fn@10 A | fn@10 B | gold in (rank <= {RA}) | gold in (rank {RA + 1}..{RB}) | gold out "
             f"| deep rows in top 10 (per issue) | of them non-gold | issues with a deep row |\n|---|---|---|---|---|---|---|---|---|---|" )

if __name__ == "__main__":
    print( header( A["R"], B["R"] ) )
    tot = collections.Counter()
    for lang in USE:
        c = collections.Counter()
        for i in ltr_data.load( lang )["inst"]:
            if i["split"] == SPLIT: count( c, i, rerank( i, predict( A, i["X"] ), A["R"] ), rerank( i, predict( B, i["X"] ), B["R"] ), A["R"] )
        tot.update( c ); print( row( lang, c, A["R"], B["R"] ), flush=True )
    print( row( "9 langs", tot, A["R"], B["R"] ) )
