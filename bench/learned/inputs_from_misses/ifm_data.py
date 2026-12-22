#!/usr/bin/env python3
# ifm_data.py — the combined re-dump (bench/ltr/pooled/redump.py's output, config r50h20: pooled first pass, shipped 20-row block) as
# plain instances for the inputs-from-misses study. One split at a time, and the split is checked on every row: a dev-B id is refused.
#   load( sets, split, out ) -> [ dict( iid, set, lang, repo, base_commit, task, gold (rows' edit_functions), gspans {(path, line): (id, last)},
#                                      ext [[i, path, name, id, kind, score, line]], X, key [(path, line, name)], names, final [ext index] ) ]
# final = the order after the SHIPPED stage-2 table (bench/stage2/model.txt) replayed with promote-only placement (pool_eval.place's
# rule, by (path, line, name)); with no block dump it is the first-pass order.
# Env: LEARNED_MULTILANG, LEARNED_MULTILANG_R2, LEARNED_MULTILANG_PY, LEARNED_FN073 (bench/learned/learned_paths.py), IFM_REDUMP (the
# re-dump's out dir), IFM_STAGE2_MODEL (default bench/stage2/model.txt of this checkout).
import os, sys, json, gzip, glob, struct, collections
import numpy as np

HERE = os.path.dirname( os.path.abspath( __file__ ) )
ML = os.environ.get( "LEARNED_MULTILANG", "" ); R2 = os.environ.get( "LEARNED_MULTILANG_R2", "" ); PY2 = os.environ.get( "LEARNED_MULTILANG_PY", "" )
F073 = os.environ.get( "LEARNED_FN073", "" )
OUT = os.environ.get( "IFM_REDUMP", os.path.join( F073, "pooled", "ltr", "redump", "out" ) )
MODEL = os.environ.get( "IFM_STAGE2_MODEL", os.path.join( HERE, "..", "..", "stage2", "model.txt" ) )
CFG = "r50h20"; HEAD = 20
EXT_CUT = int( os.environ.get( "IFM_EXT_CUT", 200 ) )   # mined sets: the ext rows kept per instance (a deep answer has 400,000)
LANGS = ( "c", "cpp", "csharp", "go", "java", "js", "ruby", "rust", "ts" )

def set_dir( s ):
    if s.startswith( "py2_" ): return os.path.join( PY2, "python_" + s[4:] ), "rows_python_" + s[4:] + ".json"
    if "_r2_" in s: return os.path.join( R2, s ), f"rows_{s}.json"
    return os.path.join( ML, s ), f"rows_{s}.json"

def lang_of( s ):
    return "python" if s.startswith( ( "py2_", "lb_" ) ) else s.split( "_" )[0]

def rows_of( s, split ):
    """{iid: row} of SPLIT only (tune | devA). The rows' own split field decides; a set named for another split yields nothing."""
    assert split in ( "tune", "devA" ) or ( split == "devB" and s == "lb_devB" and os.environ.get( "IFM_DEVB_READ" ) == "1" ), \
        "inputs-from-misses reads tune and dev-A only (and Loc-Bench dev-B once, under IFM_DEVB_READ=1: ifm_devb.py read)"
    if s.startswith( "lb_" ):
        if s != { "tune": "lb_tune", "devA": "lb_devA", "devB": "lb_devB" }[split]: return {}
        f = os.environ["LEARNED_TUNE_ROWS"] if split == "tune" else os.path.join( F073, "devset", "frozen", "datasets", "rows_czlll__Loc-Bench_V1_test_2995.json" )
        rows = { r["instance_id"]: r for r in json.load( open( f ) ) }
        if split != "tune":
            ids = { l.strip() for l in open( os.path.join( F073, "ltrfull", f"{split}_eval_ids_now.txt" ) ) if l.strip() }
            rows = { i: r for i, r in rows.items() if i in ids }
        return rows
    d, f = set_dir( s )
    if not os.path.exists( os.path.join( d, f ) ): return {}
    return { r["instance_id"]: r for r in json.load( open( os.path.join( d, f ) ) ) if r.get( "split" ) == split }

def load_trees( p ):
    L = open( p ).read().split( "\n" )
    assert L[0] == "ripwire.stage2_trees/v1"
    F, S, IF, IW, T, N, NL = map( int, L[1].split() )
    roots = list( map( int, L[2].split() ) )
    nodes = [ list( map( int, L[3 + k].split() ) ) for k in range( N ) ]
    leaves = np.array( list( map( int, L[3 + N].split() ) ), dtype=np.int64 )
    return dict( F=F, feat=np.array( [ n[0] for n in nodes ] ), thr=np.array( [ struct.unpack( "<f", struct.pack( "<I", n[1] ) )[0] for n in nodes ], dtype=np.float32 ),
                 left=np.array( [ n[2] for n in nodes ] ), right=np.array( [ n[3] for n in nodes ] ), leaves=leaves, roots=roots )

def predict_table( t, X ):
    out = np.zeros( len( X ), dtype=np.int64 )
    for r in t["roots"]:
        k = np.full( len( X ), r, dtype=np.int64 )
        while ( k >= 0 ).any():
            a = k >= 0; kk = k[a]
            k[a] = np.where( X[a, t["feat"][kk]] <= t["thr"][kk], t["left"][kk], t["right"][kk] )
        out += t["leaves"][-1 - k]
    return out

def read_feat( fp ):
    with gzip.open( fp, "rt" ) as fh:
        L = [ l.rstrip( "\n" ).split( "\t" ) for l in fh if not l.startswith( "#" ) ]
    hdr, body = L[0], L[1:]
    X = np.array( [ [ float( v ) for v in r[5:] ] for r in body ], dtype=np.float32 ).reshape( len( body ), len( hdr ) - 5 )
    return hdr[5:], X, [ ( r[1], int( r[2] ), r[4] ) for r in body ]

def final_order( ext, X, key, names, sc ):
    """ext indices after promote-only placement of block scores sc (None: the first-pass order)"""
    n = len( ext )
    if X is None or sc is None: return list( range( n ) )
    PI = names.index( "place" )
    pl = [ int( v ) if v >= 0 else 10**9 for v in X[:, PI] ]
    srt = sorted( range( len( key ) ), key=lambda k: ( -sc[k], pl[k], k ) )
    lead = srt[:HEAD] + [ k for k in srt[HEAD:] if pl[k] < HEAD ]
    pos = collections.defaultdict( list )
    for j, x in enumerate( ext ): pos[( x[1], x[6], x[2] )].append( j )
    rows, used = [], set()
    for k in lead:
        j = next( ( j for j in pos.get( key[k], () ) if j not in used ), None )
        if j is not None: used.add( j ); rows.append( j )
    return rows + [ j for j in range( n ) if j not in used ]

def qual( path, canon, name ):
    parts = canon.split( "::" )
    q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q

def gold_fns( row ):
    out = []
    for e in row["edit_functions"]:
        if ":" not in e: continue
        f, q = e.split( ":", 1 )
        q = q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
        if f + ":" + q not in out: out.append( f + ":" + q )
    return out

def load( sets, split, out=OUT, model=MODEL ):
    T = load_trees( model ); res = []
    for s in sets:
        rows = rows_of( s, split )
        for iid in sorted( rows ):
            f = os.path.join( out, s, iid.replace( "/", "__" ) + ".json.gz" )
            if not os.path.exists( f ): continue
            e = json.load( gzip.open( f ) )
            if e.get( "status" ) != "ok": continue
            row = rows[iid]; assert row.get( "split", split ) == split
            ext = e["configs"][CFG]["ext"]
            if EXT_CUT != 200 or not s.startswith( "lb_" ): ext = ext[:EXT_CUT]     # ifm_screen sets 3000, for every set
            fp = os.path.join( out, s, "feat", CFG, iid.replace( "/", "__" ) + ".tsv.gz" )
            X = key = names = sc = None
            if os.path.exists( fp ):
                names, X, key = read_feat( fp ); sc = predict_table( T, X[:, :T["F"]] )
            res.append( dict( iid=iid, set=s, lang=lang_of( s ), repo=e["repo"], base_commit=e["base_commit"], task=row.get( "problem_statement", "" ),
                              gold=gold_fns( row ), gspans={ ( g[0], g[2] ): ( g[1], g[4] ) for g in row.get( "gold_spans", [] ) },
                              ext=ext, X=X, key=key, names=names, sc=sc, final=final_order( ext, X, key, names, sc ) ) )
    return res

def is_gold( inst, x ):
    """ext row x is a gold function: by path:qual, or by the (path, line) of a gold span (Java ids are bare names)"""
    return fn_key( inst, x ) in inst["_g"] or ( x[1], x[6] ) in inst["gspans"]

def fn_key( inst, x ):
    """path:qual of an ext row (a mined row's name falls back to its id, as pool_data's loaders do)"""
    return x[1] + ":" + qual( x[1], x[3], x[2] if inst["set"].startswith( "lb_" ) else x[3] )

def gold_places( inst ):
    """{gold key: 0-based place among distinct functions of the final order, or None}; gold key = path:qual or the span's id"""
    inst["_g"] = set( inst["gold"] )
    seen, out = [], {}
    for j in inst["final"]:
        x = inst["ext"][j]
        q = fn_key( inst, x )
        k = q if ( x[1], x[6] ) not in inst["gspans"] else "@" + x[1] + ":" + str( x[6] )
        if k in seen: continue
        seen.append( k )
        if is_gold( inst, x ):
            gk = q if q in inst["_g"] else inst["gspans"][( x[1], x[6] )][0]
            out.setdefault( gk, len( seen ) - 1 )
    return out, seen
