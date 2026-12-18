#!/usr/bin/env python3
# pool_data.py — one loader for the stage-2 training/eval instances of every language: the nine mined languages (bench/learned/multilang,
# LEARNED_MULTILANG/<lang>/dump/<iid>.json + feat/s2_<q>/<iid>.tsv) and Python (the full-issue tune dump and the dev dump of
# bench/stage2/README.md). Each instance becomes a dict:
#   iid lang repo split   identity; split = tune | devA | devB (the language's own repo-disjoint split)
#   base     the stage-2-OFF answer order, [(path, name, canon, line)] (multilang: run B's 200 rows; Python: the off run's ext rows)
#   gfn gfile               gold "path:qual" functions (edit_functions, .__init__ folded) and gold files, in the rows' order
#   X        float32 [rows x 22] the binary's own stage-2 features (kStage2FeatNames order), or None when no dump (stage 2 did not fire)
#   key      [(path, line, name)] per X row; kind  the dump's kind tag per X row; task  the issue text (problem_statement);  y  int8 labels per X row (1 = a gold function, matched by path:qual OR (path, line) of a
#            gold span: Java ids are bare names, so overloads share one id and only (path, line) tells them apart)
# Cached per (set, query) as a pickle under POOL_WORK (float32 only, ~1 GB in all). Nothing here trains or scores.
import os, sys, json, glob, gzip, pickle, tempfile, collections
import numpy as np

sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "learned" ) )
from benchkit import gold_lists   # the shared gold canon (bench/learned/benchkit.py)
import learned_paths as LP   # one data root, RIPWIRE_LEARNED_DATA, and one override variable per location (bench/learned/learned_paths.py)
ML = LP.at( "LEARNED_MULTILANG", "multilang" )   # the mined languages (bench/learned/multilang): <lang>/{dump,feat,rows_<lang>.json,*_ids.txt}
F073 = LP.at( "LEARNED_FN073", "fn073" )          # the Python stage-2 research layout: ltrfull/, runs/, devset/frozen/datasets/
WORK = os.environ.get( "POOL_WORK", os.path.join( F073, "pooled" ) )   # this package's caches (instances, spans) and outputs
LANGS = ( "c", "cpp", "csharp", "go", "java", "js", "ruby", "rust", "ts" )
PY = dict(
    tune=dict( feat=f"{F073}/ltrfull/s2feat_tune_full", off=f"{F073}/runs/ltrfull_tune_full_s2null_ext.json",
               rows=LP.TUNE_ROWS, ids=None ),
    dev=dict( feat=f"{F073}/ltrfull/s2feat_dev_old", off=f"{F073}/runs/dev_full_old_off_ext.json",
              rows=f"{F073}/devset/frozen/datasets/rows_czlll__Loc-Bench_V1_test_2995.json",
              ids=dict( devA=f"{F073}/ltrfull/devA_eval_ids_now.txt", devB=f"{F073}/ltrfull/devB_eval_ids_now.txt" ) ) )

def qual( path, name, canon ):
    parts = canon.split( "::" )
    q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q

def gold_of( edit_functions ):
    """(gold functions, gold files): bench/learned/benchkit.py gold_lists, the canon compare.py scores with, in this module's order"""
    gfile, _, gfn = gold_lists( edit_functions )
    return gfn, gfile

def read_feat( fp ):
    op = gzip.open if fp.endswith( ".gz" ) else open
    with op( fp, "rt" ) as fh:
        L = [ l.rstrip( "\n" ).split( "\t" ) for l in fh if not l.startswith( "#" ) ]
    hdr, body = L[0], L[1:]
    # a name holding tabs (an AsciiDoc section titled with a code block, 12-17 spring-ai-7082) was written raw before the binary's dump wrote
    # them as spaces (rw::appendTsvField, forstage2check L7): fold the extra fields back into the name, joined by a space as the binary now does
    body = [ r if len( r ) <= len( hdr ) else r[:4] + [ " ".join( r[4:len( r ) - len( hdr ) + 5] ) ] + r[len( r ) - len( hdr ) + 5:] for r in body ]
    X = np.array( [ [ float( v ) for v in r[5:] ] for r in body ], dtype=np.float32 ).reshape( len( body ), len( hdr ) - 5 )
    key = [ ( r[1], int( r[2] ), r[4] ) for r in body ]
    return hdr[5:], X, key, [ r[3] for r in body ]

def label( key, canon_of, gfn, spans ):
    g = set( gfn )
    return np.array( [ 1 if ( p + ":" + qual( p, n, canon_of.get( ( p, l ), n ) ) in g or ( p, l ) in spans ) else 0 for p, l, n in key ], dtype=np.int8 )

def publish( res, cache ):
    """pickle res to cache through a temp file unique to this writer (two fits loading the same set at once each publish whole), removed
    if the write fails"""
    d = os.path.dirname( cache ); os.makedirs( d, exist_ok=True )
    fd, tmp = tempfile.mkstemp( dir=d, prefix=os.path.basename( cache ) + ".", suffix=".tmp" )
    try:
        with os.fdopen( fd, "wb" ) as fh: pickle.dump( res, fh, protocol=4 )
        os.replace( tmp, cache )
    except BaseException:
        if os.path.exists( tmp ): os.unlink( tmp )
        raise

def load_lang( lang, q="qfull" ):
    cache = os.path.join( WORK, f"inst_{lang}_{q}.pkl" )
    if os.path.exists( cache ): return pickle.load( open( cache, "rb" ) )
    D = os.path.join( ML, lang )
    split = {}
    for s in ( "tune", "devA", "devB" ):
        for l in open( os.path.join( D, f"{s}_ids.txt" ) ):
            if l.strip(): split[l.strip()] = s
    rows = { r["instance_id"]: r for r in json.load( open( os.path.join( D, f"rows_{lang}.json" ) ) ) }
    out, names, miss = [], None, collections.Counter()
    for iid in sorted( split ):
        d = json.load( open( os.path.join( D, "dump", iid + ".json" ) ) )
        if d.get( "status" ) != "ok": miss["not-ok"] += 1; continue
        run = d["runs"][q]
        if "same_as" in run: run = d["runs"][run["same_as"]]
        canon_of = { ( e[1], e[6] ): e[3] for e in run["ext"] }
        base = []
        for p, n, k, l in run["B"]:
            c = canon_of.get( ( p, l ) )
            if c is None: miss["base-no-canon"] += 1; c = n
            base.append( ( p, n, c, l ) )
        C = [ ( p, n, canon_of.get( ( p, l ), n ), l ) for p, n, k, l in run["C"] ]
        gfn, gfile = gold_of( rows[iid]["edit_functions"] )
        spans = { ( s[0], s[2] ) for s in rows[iid].get( "gold_spans", [] ) }
        X = key = y = kind = None
        sf = run.get( "s2_file" )
        fp = os.path.join( D, "feat", "s2_" + ( q if run is d["runs"][q] else "q1200" ), sf ) if sf else None
        if fp and not os.path.exists( fp ) and os.path.exists( fp + ".gz" ): fp += ".gz"
        if fp and os.path.exists( fp ):
            nm, X, key, kind = read_feat( fp )
            if names is None: names = nm
            assert nm == names, fp
            y = label( key, canon_of, gfn, spans )
        else: miss["no-s2-dump"] += 1
        out.append( dict( iid=iid, lang=lang, repo=d["repo"], split=split[iid], base=base, C=C, gfn=gfn, gfile=gfile, X=X, key=key, y=y,
                          kind=kind, task=rows[iid].get( "problem_statement", "" ) ) )
    res = dict( names=names, inst=out, miss=dict( miss ) )
    publish( res, cache )
    return res

def load_py( which ):
    """which = tune | dev (dev carries split devA / devB from the research id lists)"""
    cache = os.path.join( WORK, f"inst_python_{which}.pkl" )
    if os.path.exists( cache ): return pickle.load( open( cache, "rb" ) )
    cfg = PY[which]
    rows = { r["instance_id"]: r for r in json.load( open( cfg["rows"] ) ) }
    ext = json.load( open( cfg["off"] ) )
    split = {}
    if cfg["ids"]:
        for s, f in cfg["ids"].items():
            for l in open( f ):
                if l.strip(): split[l.strip()] = s
    else:
        for i in ext: split[i] = "tune"
    out, names, miss = [], None, collections.Counter()
    for iid in sorted( split ):
        if iid not in ext or iid not in rows: miss["no-off-row"] += 1; continue
        er = ext[iid]["rows"]
        canon_of = { ( e[1], e[6] ): e[3] for e in er }
        base = [ ( e[1], e[2], e[3], e[6] ) for e in er ]
        gfn, gfile = gold_of( rows[iid]["edit_functions"] )
        fp = os.path.join( cfg["feat"], iid.replace( "/", "__" ) + ".tsv" )
        X = key = y = kind = None
        if os.path.exists( fp ):
            nm, X, key, kind = read_feat( fp )
            if names is None: names = nm
            assert nm == names, fp
            y = label( key, canon_of, gfn, set() )
        else: miss["no-s2-dump"] += 1
        out.append( dict( iid=iid, lang="python", repo=rows[iid]["repo"], split=split[iid], base=base, C=None, gfn=gfn, gfile=gfile, X=X,
                          key=key, y=y, kind=kind, task=rows[iid].get( "problem_statement", "" ) ) )
    res = dict( names=names, inst=out, miss=dict( miss ) )
    publish( res, cache )
    return res

if __name__ == "__main__":
    for a in sys.argv[1:]:
        r = load_py( a.split( ":", 1 )[1] ) if a.startswith( "python:" ) else load_lang( a )
        I = r["inst"]
        sp = collections.Counter( i["split"] for i in I )
        nd = sum( 1 for i in I if i["X"] is not None )
        npos = sum( 1 for i in I if i["X"] is not None and i["y"].sum() > 0 )
        print( f"{a}: {len( I )} instances {dict( sp )}; {nd} with a stage-2 dump, {npos} with a gold row in it; "
               f"{sum( len( i['y'] ) for i in I if i['X'] is not None )} rows; miss {r['miss']}", flush=True )
