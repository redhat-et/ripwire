#!/usr/bin/env python3
# lbscore.py — LocAgent-exact scoring of ANY ranked candidate list, copied from fresh/eval/compare.py score() (same convention: gold from
# edit_functions only; file@k from the per-primary-gold-file rank of first appearance in the top-200 rows; fn@k / module@k from the
# top-50 rows, qualified by canon; hit = min(k, |gold|) gold in top-k). The only change: the rows are passed in, so a reranked list can
# be scored offline without re-running the harness. score_sidecar() scores a harness sidecar record and must agree with compare.py.
import json, os

ROWS = os.environ.get( "COMPARE_ROWS", "rows_czlll__Loc-Bench_V1_test_560.json" )   # the Loc-Bench V1 rows json; COMPARE_ROWS names its path
_row_by = None
def row_by():
    global _row_by
    if _row_by is None: _row_by = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }
    return _row_by

def qual( path, name, canon ):
    parts = canon.split( "::" )
    q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q

def la_hit( pred, gold, k ):
    top = pred[:k]
    return sum( g in top for g in gold ) == min( k, len( gold ) )

def gold_of( iid ):
    ef = [ e for e in row_by()[iid]["edit_functions"] if ":" in e ]
    gfile, gmod, gfn = [], [], []
    for e in ef:
        f, q = e.split( ":", 1 )
        if f not in gfile: gfile.append( f )
        m = f + ":" + q.split( "." )[0]
        if m not in gmod: gmod.append( m )
        q2 = q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
        if f + ":" + q2 not in gfn: gfn.append( f + ":" + q2 )
    return gfile, gmod, gfn

def file_ranks( paths, primary, basename_unique ):
    # first-appearance order of paths in the top-200 rows; basename fallback only when the basename is unique in the universe
    order, seen = [], set()
    for p in paths[:200]:
        if p not in seen: seen.add( p ); order.append( p )
    out = {}
    for g in primary:
        gb = os.path.basename( g ); r = None
        for i, p in enumerate( order ):
            if p == g or ( basename_unique( gb ) and os.path.basename( p ) == gb ): r = i; break
        out[g] = r
    return out

def score_rows( iid, top_rows, fr ):
    # top_rows: [(path, name, canon)] in rank order (at least 50 when available); fr: {primary gold file: rank or None}
    gfile, gmod, gfn = gold_of( iid )
    out = {}
    for k in ( 1, 5, 10 ):
        out[f"file@{k}"] = sum( fr.get( f ) is not None and fr[f] < k for f in gfile ) == min( k, len( gfile ) )
    pm, pf = [], []
    for path, name, canon in top_rows[:50]:
        q = qual( path, name, canon )
        m = path + ":" + q.split( "." )[0]; fn = path + ":" + q
        if m not in pm: pm.append( m )
        if fn not in pf: pf.append( fn )
    for k in ( 5, 10 ):
        out[f"fn@{k}"] = la_hit( pf, gfn, k ); out[f"module@{k}"] = la_hit( pm, gmod, k )
    return out

def score_sidecar( iid, rec ):
    ar = rec["arms"][0] if rec["arms"] else dict( top=[], primary_file_ranks={} )
    return score_rows( iid, [ tuple( t ) for t in ar["top"] ], ar.get( "primary_file_ranks", {} ) )

if __name__ == "__main__":
    import sys
    side = json.load( open( sys.argv[1] + "_sidecar.json" ) )
    S = { i: score_sidecar( i, side[i] ) for i in side }
    n = len( S )
    for m in ( "file@1", "file@5", "file@10", "fn@5", "fn@10", "module@10" ):
        print( f"{m}: {100.0 * sum( S[i][m] for i in S ) / n:.2f}  (n={n})" )
