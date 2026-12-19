#!/usr/bin/env python3
# topfile.py — the TOP-SLOT FILE CHOOSER after stage 2 (src/forstage2topfile.h; opt-in RIPWIRE_STAGE2_TOPFILE=<table>): the Python reference
# of its candidates and features, read by the research fit (lane 8, 2026-12-18) and by the gate test/stage2topfilecheck.sh.
#
# Stage 2 sorts its neighbourhood by its table's score (ties: the earlier place). The chooser looks at the first K of those rows (the
# answer's first K rows: stage 2's lead is them, in that order). Each distinct file there is a candidate; its representative is its first
# row. A second tree table scores the candidates; the best (ties: the earlier position) moves its representative to slot 0, the rows before
# it shift down one, nothing else moves. The first K rows stay the same set, so fn@5, fn@10 and file@10 cannot change: only the top slot.
#
# The candidate columns (CN, in table order), from the stage-2 feature rows (X, kStage2FeatNames order, 31 columns) and scores (int64
# fixed point at 2^-shift):
#   neglogpos pos is_top   -ln(1 + j), j, 1 when j == 0, where j is the representative's position among the first K
#   ds ds2                 (score - top score) / 2^shift of the representative, and of the file's second-best neighbourhood row (-64 if none)
#   n_k n20                the file's rows among the first K and the first 20 sorted rows
#   is_init                1 when the basename is __init__.py, mod.rs, lib.rs, or index.<anything> (a package's entry file)
#   rep_*                  the representative's own stage-2 columns (REP)
#   file_*                 the file's neighbourhood aggregates: max body_rel, max cover_rel, max title_cover, max name_in_task,
#                          ln(1 + rows), and its rank among the neighbourhood's files by (max cover_rel desc, max body_rel desc, path asc)
#                          and by (max title_cover desc, max cover_rel desc, path asc)
# A table reads these columns as float32, the same values the binary computes (float maxima of float columns; the logs in double, then
# rounded to float32).
import math
import numpy as np

K = 5
XN = ( "neglogplace", "place", "filerank", "infilerank", "sizebucket", "hasbody", "body", "body_rel", "cover", "cover_rel", "cover_sqrt",
       "cover_sqrt_rel", "cover_band", "share", "exclusive", "name_in_task", "revcover", "anchor_same", "anchor_cross", "family", "caller_terms",
       "error_type", "nested", "n_inner", "twin_files", "twin_otherdir", "twin_bigger", "decl_def_elsewhere", "file_twin_share", "file_twin_files",
       "title_cover" )
REP = ( "place", "filerank", "infilerank", "sizebucket", "body_rel", "cover_rel", "cover_band", "name_in_task", "title_cover", "n_inner",
        "share", "exclusive", "anchor_same", "family" )
FA = ( "body_max", "cover_max", "title_max", "nit_any", "rows_log", "cover_rank", "title_rank" )
CN = ( "neglogpos", "pos", "is_init", "is_top", "ds", "ds2", "n_k", "n20" ) + tuple( "rep_" + c for c in REP ) + tuple( "file_" + c for c in FA )
NO_SECOND = -64.0

def is_init( p ):
    b = p.rsplit( "/", 1 )[-1]
    return b in ( "__init__.py", "mod.rs", "lib.rs" ) or b.split( "." )[0] == "index"

def order( key, X, sc ):
    """stage 2's sort: score desc, then the earlier place (X's place column; -1 = past the order), then block order"""
    PI = XN.index( "place" )
    pl = [ int( v ) if v >= 0 else 10**9 for v in X[:, PI] ]
    return sorted( range( len( key ) ), key=lambda k: ( -int( sc[k] ), pl[k], k ) )

def file_aggregates( key, X ):
    """per block row: its file's (body_max, cover_max, title_max, nit_any, rows_log, cover_rank, title_rank)"""
    bi, ci, ti, ni = ( XN.index( c ) for c in ( "body_rel", "cover_rel", "title_cover", "name_in_task" ) )
    best = {}
    for r, k in enumerate( key ):
        p = k[0]
        t = float( X[r, ti] )
        b = best.get( p )
        if b is None: best[p] = b = [ -math.inf, -math.inf, 0.0, 0.0, 0 ]
        b[0] = max( b[0], float( X[r, bi] ) ); b[1] = max( b[1], float( X[r, ci] ) )
        if t == t: b[2] = max( b[2], t )   # nan = a row the offline side file never listed (the binary has none)
        b[3] = max( b[3], float( X[r, ni] ) ); b[4] += 1
    crank = { p: n for n, p in enumerate( sorted( best, key=lambda p: ( -best[p][1], -best[p][0], p ) ) ) }
    trank = { p: n for n, p in enumerate( sorted( best, key=lambda p: ( -best[p][2], -best[p][1], p ) ) ) }
    return { p: ( b[0], b[1], b[2], b[3], math.log1p( b[4] ), float( crank[p] ), float( trank[p] ) ) for p, b in best.items() }

def candidates( key, X, sc, shift ):
    """-> (srt, positions j of the representatives, float32 matrix [cands x len(CN)]); fewer than 2 candidates -> (srt, [], None)"""
    srt = order( key, X, sc )
    top = min( K, len( srt ) )
    reps, seen = [], set()
    for j in range( top ):
        p = key[srt[j]][0]
        if p not in seen: seen.add( p ); reps.append( j )
    if len( reps ) < 2: return srt, [], None
    fa = file_aggregates( key, X )
    rows_of = {}
    for k in srt: rows_of.setdefault( key[k][0], [] ).append( k )
    s0 = int( sc[srt[0]] ); den = float( 1 << shift )
    M = []
    for j in reps:
        k = srt[j]; p = key[k][0]; fr = rows_of[p]
        v = [ -math.log1p( j ), float( j ), 1.0 if is_init( p ) else 0.0, 1.0 if j == 0 else 0.0,
              float( int( sc[k] ) - s0 ) / den, ( float( int( sc[fr[1]] ) - s0 ) / den ) if len( fr ) > 1 else NO_SECOND,
              float( sum( 1 for q in range( top ) if key[srt[q]][0] == p ) ), float( sum( 1 for q in range( min( 20, len( srt ) ) ) if key[srt[q]][0] == p ) ) ]
        v += [ float( X[k, XN.index( c )] ) for c in REP ]
        v += list( fa[p] )
        M.append( v )
    return srt, reps, np.array( M, dtype=np.float32 )

def load_table( path ):
    """a ripwire.stage2_topfile_trees/v1 table: pool_eval's tree layout plus a start (init feature, fixed-point weight)"""
    import pool_eval
    return pool_eval.load_trees( path, schema="ripwire.stage2_topfile_trees/v1", start=True )

def predict( t, M ):
    """int64 fixed point, as learnedTreesPredict: llround( f[IF] * IW ) then each tree's leaf in tree order"""
    import pool_eval
    start = np.array( [ _llround( float( v ) * float( t["IW"] ) ) for v in M[:, t["IF"]] ], dtype=np.int64 )
    return start + pool_eval.predict_table( t, M )

def _llround( v ):   # C's llround: half away from zero
    return int( math.floor( v + 0.5 ) ) if v >= 0 else -int( math.floor( -v + 0.5 ) )

def choose( M, score ):
    """the chosen candidate: the highest score, ties to the earlier position"""
    return max( range( len( M ) ), key=lambda c: ( score[c], -float( M[c][1] ) ) )   # int64 (the table) or float (a fit's curve): never cast

def write_table( m, path, init_feature, init_weight, shift=20 ):
    """m: a fitted LambdaMART (bench/ltr/lambdamart.py); writes the topfile format (stage2table.flat's tree layout)"""
    import os, sys
    sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )
    from stage2table import flat, SHIFT
    assert shift == SHIFT
    feat, thr, left, right, leaves, roots = flat( m )
    with open( path, "w" ) as f:
        f.write( f"ripwire.stage2_topfile_trees/v1\n{len( CN )} {SHIFT} {init_feature} {_llround( init_weight * ( 1 << SHIFT ) )} {len( roots )} {len( feat )} {len( leaves )}\n" )
        f.write( " ".join( map( str, roots ) ) + "\n" )
        for k in range( len( feat ) ): f.write( f"{feat[k]} {thr[k]} {left[k]} {right[k]}\n" )
        f.write( " ".join( map( str, leaves ) ) + "\n" )

def read_s2_dump( path ):
    """a RIPWIRE_STAGE2_FEATURES file -> (key [(path, line, name)], X float32 [rows x 31])"""
    L = [ l.rstrip( "\n" ).split( "\t" ) for l in open( path, encoding="utf-8" ) if not l.startswith( "#" ) ]
    hdr = L[0]
    assert tuple( hdr[5:5 + len( XN )] ) == XN, hdr[5:]
    key = [ ( r[1], int( r[2] ), r[4] ) for r in L[1:] ]
    X = np.array( [ [ float( v ) for v in r[5:5 + len( XN )] ] for r in L[1:] ], dtype=np.float32 ).reshape( len( key ), len( XN ) )
    return key, X

def read_tf_dump( path ):
    """a RIPWIRE_STAGE2_TOPFILE_FEATURES file (id path line kind name j, the CN columns, score) -> (header columns from j on,
    [(path, line, name, j, float32 columns, score or None)])"""
    L = [ l.rstrip( "\n" ).split( "\t" ) for l in open( path, encoding="utf-8" ) if not l.startswith( "#" ) ]
    rows = []
    for r in L[1:]:
        rows.append( ( r[1], int( r[2] ), r[4], int( r[5] ), np.array( [ float( v ) for v in r[6:6 + len( CN )] ], dtype=np.float32 ),
                       int( r[6 + len( CN )] ) if r[6 + len( CN )] != "" else None ) )
    return L[0][2:], rows

def gate( s2dump, tfdump, s2table, tftable=None ):
    """the binary's candidates, columns and scores against this reference over the binary's own stage-2 feature dump. -> list of
    mismatches (empty = parity), and a one-line summary"""
    import pool_eval
    key, X = read_s2_dump( s2dump )
    T = pool_eval.load_trees( s2table )
    shift = int( open( s2table ).read().split( "\n" )[1].split()[1] )
    sc = pool_eval.predict_table( T, X )
    srt, reps, M = candidates( key, X, sc, shift )
    hdr, rows = read_tf_dump( tfdump )
    bad = []
    if tuple( hdr[4:4 + len( CN )] ) != CN: bad.append( f"header {hdr[4:]} != {CN}" )
    if M is None:
        if rows: bad.append( f"the reference has no choice, the binary dumped {len( rows )} candidates" )
        return bad, "no choice (fewer than 2 candidate files)"
    if len( rows ) != len( reps ): return bad + [ f"{len( rows )} candidates, the reference {len( reps )}" ], ""
    sco = predict( load_table( tftable ), M ) if tftable else None
    for c, ( j, r ) in enumerate( zip( reps, rows ) ):
        k = srt[j]
        if ( r[0], r[1], r[2], r[3] ) != ( key[k][0], key[k][1], key[k][2], j ):
            bad.append( f"candidate {c}: binary {r[:4]}, reference {key[k] + ( j, )}" ); continue
        diff = [ CN[f] for f in range( len( CN ) ) if r[4][f].tobytes() != M[c][f].tobytes() ]
        if diff: bad.append( f"candidate {c} ({r[0]}): columns differ: " + ", ".join( f"{n} {r[4][CN.index( n )]!r} vs {M[c][CN.index( n )]!r}" for n in diff[:4] ) )
        if sco is not None and r[5] != int( sco[c] ): bad.append( f"candidate {c}: score {r[5]} vs reference {int( sco[c] )}" )
    pick = choose( M, sco ) if sco is not None else 0
    return bad, f"{len( reps )} candidates, {len( CN )} columns each" + ( f", reference picks position {reps[pick]}" if sco is not None else "" )

if __name__ == "__main__":
    import sys
    if len( sys.argv ) >= 5 and sys.argv[1] == "gate":
        bad, summary = gate( *sys.argv[2:6] ) if len( sys.argv ) > 5 else gate( *sys.argv[2:5] )
        for b in bad: print( "MISMATCH", b )
        print( ( "parity: " if not bad else "DIFFER: " ) + summary )
        sys.exit( 1 if bad else 0 )
    print( "usage: topfile.py gate S2_FEATURES.tsv TOPFILE_FEATURES.tsv STAGE2_TABLE.txt [TOPFILE_TABLE.txt]" ); sys.exit( 2 )
