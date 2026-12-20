#!/usr/bin/env python3
# s2sim.py — offline replay of stage 2's PROMOTE-ONLY placement (src/forstage2learn.h applyStage2 / stage2Lead) from a stage-2 feature
# dump, the SAME binary+query's stage-2-OFF run (the pre-stage order) and a tree table; scores the result LocAgent-exact (lbscore).
#   s2sim.py <off-prefix> <s2feat-dir> <models: models.json | one .txt> <rows.json> <ids> <out.json> [--check=<on-prefix>] [--head=20]
# Variants:
#   none   the shipped placement (the lead = the table's top headRows of the set, then the head rows they displaced)
#   file1  row 1's FILE never changes: slot 0 goes to the best-scored lead row in the pre-stage row 1's file
#   row1   row 1 never changes: the pre-stage row 1 keeps slot 0, the rest of the lead follows
# --check: the replay of `none` against the binary's own stage-2-ON run (agreement of every metric, per instance).
import json, os, struct, sys
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "ltr" ) )   # bench/ltr/lbscore.py
import lbscore

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
OFF, FEAT, MODELS, ROWS, IDS, OUT = ARGS
HEAD = int( OPT.get( "head", 20 ) )
lbscore.ROWS = ROWS
ids = [ l.strip() for l in open( IDS ) if l.strip() ]

def load_trees( p ):
    L = open( p ).read().split( "\n" )
    assert L[0] == "ripwire.stage2_trees/v1"
    F, S, IF, IW, T, N, NL = map( int, L[1].split() )
    roots = list( map( int, L[2].split() ) )
    nodes = [ list( map( int, L[3 + k].split() ) ) for k in range( N ) ]
    leaves = np.array( list( map( int, L[3 + N].split() ) ), dtype=np.int64 )
    feat = np.array( [ n[0] for n in nodes ], dtype=np.int64 )
    thr = np.array( [ struct.unpack( "<f", struct.pack( "<I", n[1] ) )[0] for n in nodes ], dtype=np.float32 )
    left = np.array( [ n[2] for n in nodes ], dtype=np.int64 ); right = np.array( [ n[3] for n in nodes ], dtype=np.int64 )
    assert IW == 0
    return feat, thr, left, right, leaves, roots
_tc = {}
def predict( p, X ):
    if p not in _tc: _tc[p] = load_trees( p )
    feat, thr, left, right, leaves, roots = _tc[p]
    out = np.zeros( len( X ), dtype=np.int64 )
    for r in roots:
        k = np.full( len( X ), r, dtype=np.int64 )
        while ( k >= 0 ).any():
            a = k >= 0; kk = k[a]
            k[a] = np.where( X[a, feat[kk]] <= thr[kk], left[kk], right[kk] )
        out += leaves[-1 - k]
    return out

model_of = json.load( open( MODELS ) ) if MODELS.endswith( ".json" ) else None   # MODELS == "hand": the hand blend (no table)
ext_off = json.load( open( OFF + "_ext.json" ) ); side_off = json.load( open( OFF + "_sidecar.json" ) )
chk = OPT.get( "check" )
ext_on = json.load( open( chk + "_ext.json" ) ) if chk else {}
side_on = json.load( open( chk + "_sidecar.json" ) ) if chk else {}

def score( iid, rows ):
    s = side_off[iid]; bc = s.get( "gold_basename_counts", {} )
    primary = sorted( ( s["arms"][0].get( "primary_file_ranks" ) or {} ).keys() ) if s["arms"] else []
    fr = lbscore.file_ranks( [ r[0] for r in rows[:200] ], primary, lambda b: bc.get( b, 0 ) == 1 )
    out = lbscore.score_rows( iid, [ ( r[0], r[1], r[2] ) for r in rows[:50] ], fr )
    gfile, gmod, gfn = lbscore.gold_of( iid )
    pf = []
    for path, name, canon in [ ( r[0], r[1], r[2] ) for r in rows[:50] ]:
        q = path + ":" + lbscore.qual( path, name, canon )
        if q not in pf: pf.append( q )
    out["fn@1"] = lbscore.la_hit( pf, gfn, 1 )
    return { k: bool( v ) for k, v in out.items() }

res = { v: {} for v in ( "off", "none", "file1", "row1" ) }
stat = dict( nodump=0, notfound=0, file1_changed=0, row1_changed=0, nolead_in_off=0 )
agree = {}
for iid in ids:
    if iid not in side_off or iid not in ext_off: continue
    base = [ ( r[1], r[2], r[3], r[6] ) for r in ext_off[iid]["rows"] ]          # (path, name, canon, line), pre-stage order
    res["off"][iid] = score( iid, base )
    fp = os.path.join( FEAT, iid.replace( "/", "__" ) + ".tsv" )
    mp = ( model_of or {} ).get( iid ) if model_of is not None else MODELS
    if not os.path.exists( fp ) or mp is None:
        stat["nodump"] += 1
        for v in ( "none", "file1", "row1" ): res[v][iid] = res["off"][iid]
        continue
    L = [ l.rstrip( "\n" ).split( "\t" ) for l in open( fp ) if not l.startswith( "#" ) ]
    hdr, body = L[0], L[1:]
    pi = hdr.index( "place" )
    X = np.array( [ [ float( v ) for v in r[5:] ] for r in body ], dtype=np.float32 )
    if mp == "hand":   # -ln( 1 + place ) + 3.0 * body / max body (RIPWIRE_STAGE2=1's built-in weight 30/10)
        pl = X[:, hdr.index( "place" ) - 5].astype( np.float64 ); bd = X[:, hdr.index( "body" ) - 5].astype( np.float64 )
        sc = -np.log1p( np.where( pl >= 0, pl, 1e9 ) ) + 3.0 * bd / max( bd.max(), 1e-300 )
    else:
        sc = predict( mp, X )
    place = [ int( float( r[pi] ) ) if float( r[pi] ) >= 0 else 10**9 for r in body ]
    srt = sorted( range( len( body ) ), key=lambda k: ( -sc[k], place[k], k ) )
    take = srt[:HEAD]
    lead = take + [ k for k in srt[HEAD:] if place[k] < HEAD ]
    # identity: (path, line) -> a pre-stage answer row; canon for rows not in it from the ON run's rows
    pos = { ( b[0], b[3] ): n for n, b in enumerate( base ) }
    oncanon = { ( r[1], r[6] ): ( r[2], r[3] ) for r in ext_on.get( iid, {} ).get( "rows", [] ) }
    def row_of( k ):
        path, line, name = body[k][1], int( body[k][2] ), body[k][4]
        n = pos.get( ( path, line ) )
        if n is not None: return base[n]
        stat["notfound"] += 1
        nm, cn = oncanon.get( ( path, line ), ( name, name ) )
        return ( path, nm, cn, line )
    first = next( ( k for k in range( len( body ) ) if place[k] == 0 ), None )
    def assemble( ld ):
        rows = [ row_of( k ) for k in ld ]
        keys = { ( r[0], r[3] ) for r in rows }
        return rows + [ b for b in base if ( b[0], b[3] ) not in keys ]
    res["none"][iid] = score( iid, assemble( lead ) )
    if OPT.get( "debug" ) == iid:
        rp = assemble( lead )
        for n in range( 12 ):
            o = ext_on[iid]["rows"][n] if ext_on else None
            print( f"{n:2d} replay {rp[n][0]}:{rp[n][3]} {rp[n][1]}   bin {o[1] + ':' + str( o[6] ) + ' ' + o[2] if o else ''}" )
        print( "lead", [ ( body[k][1], body[k][2], float( sc[k] ), place[k] ) for k in lead[:8] ] )
    if first is None:
        stat["nolead_in_off"] += 1
        res["file1"][iid] = res["none"][iid]; res["row1"][iid] = res["none"][iid]
    else:
        f0 = body[first][1]
        if body[lead[0]][1] != f0:
            stat["file1_changed"] += 1
            k1 = next( k for k in lead if body[k][1] == f0 )
            res["file1"][iid] = score( iid, assemble( [ k1 ] + [ k for k in lead if k != k1 ] ) )
        else: res["file1"][iid] = res["none"][iid]
        if lead[0] != first:
            stat["row1_changed"] += 1
            res["row1"][iid] = score( iid, assemble( [ first ] + [ k for k in lead if k != first ] ) )
        else: res["row1"][iid] = res["none"][iid]
    if chk and iid in side_on:
        on = lbscore.score_sidecar( iid, side_on[iid] )
        agree[iid] = all( on[m] == res["none"][iid][m] for m in ( "file@1", "file@10", "fn@5", "fn@10" ) )
n = len( res["off"] )
print( f"# {n} instances; {stat}" )
for v in res:
    print( f"{v:6s} " + " ".join( f"{m} {100.0 * sum( res[v][i][m] for i in res[v] ) / n:.2f}" for m in ( "fn@1", "fn@5", "fn@10", "file@1", "file@10" ) ) )
offs = { i: lbscore.score_sidecar( i, side_off[i] ) for i in res["off"] }
print( f"# off replay (ext rows) vs the off run's own sidecar: agree on file@1/file@10/fn@5/fn@10 for "
       f"{sum( all( offs[i][m] == res['off'][i][m] for m in ( 'file@1', 'file@10', 'fn@5', 'fn@10' ) ) for i in offs )} / {len( offs )}" )
if chk:
    print( f"# check vs {chk}: replay agrees with the binary on file@1/file@10/fn@5/fn@10 for {sum( agree.values() )} / {len( agree )} instances" )
    if side_on:
        on = { i: lbscore.score_sidecar( i, side_on[i] ) for i in res["off"] if i in side_on }
        print( "binary " + " ".join( f"{m} {100.0 * sum( on[i][m] for i in on ) / len( on ):.2f}" for m in ( "fn@5", "fn@10", "file@1", "file@10" ) ) )
json.dump( dict( stat=stat, res=res ), open( OUT, "w" ) )
