#!/usr/bin/env python3
# ltr_data.py — the first-pass (LTR) instances of every language, from the binary's own feature dumps (RIPWIRE_LTR_FEATURES, schema
# ripwire.ltr_features/v2, written with RIPWIRE_LTR=0 so the rows are in the pre-rerank order): the nine mined languages
# (bench/learned/multilang: LEARNED_MULTILANG/<lang>/feat/ltr_<q>/<key>.tsv.gz, gold from rows_<lang>.json) and Python's research tune set
# (LEARNED_FN073/ltrfull/dump_tune, keyed as build_dataset.py keys it, the full issue as the query; gold from the tune rows). Each
# instance becomes a dict:
#   iid lang repo split     identity; split = tune | devA | devB (mined: the language's own repo-disjoint split; Python: tune only)
#   chars                   the task's length in bytes (the binary reranks only at 200+)
#   X      float32 [n x 65] the first KEEP rows of the pool in rank order (KEEP = 200: no rerank reaches further, no metric reads further)
#   y      int8 [n]         graded: 2 a gold function, 1 another row of a gold file, 0 else (build_dataset.py's labels)
#   head   bool [n]         the row is a head candidate: positive final score (the binary reranks the first R of these, in rank order)
#   train  bool [n]         a training row at any R: a ranked row (gen & 1), train_final.py's set (with rank <= R applied by the caller)
#   rank   int32 [n]        the pre-rerank rank
#   mid    [n]              each row's id for the distinct-function metrics: the gold function it matched, else its path:qual (pool_data.qual)
#   path   [n]              each row's file
#   gfn gfile               the gold functions (path:qual) and files
#   gold_at {gfn: pool position} for every gold function found ANYWHERE in the pool (block reach reads positions past KEEP)
# A gold row is matched by path:qual, or (mined) by the (path, line) of a gold span: Java ids are bare names, so overloads share one id.
#   ltr_data.py LANG|python|py2 ...   -> POOL_WORK/ltr/inst_<lang>.pkl, and a coverage line per language
# py2 = Python round 2 (LEARNED_MULTILANG_PY/python_tune and python_devA, the mined layout), tagged lang=python.
import os, sys, json, gzip, pickle, collections
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "stage2", "pooled" ) )
from pool_data import ML, F073, WORK, LANGS, LP, qual, gold_of

KEEP = 200
LTR_WORK = os.path.join( WORK, "ltr" )
PY_DUMP = os.path.join( F073, "ltrfull", "dump_tune" )
ML_PY = LP.at( "LEARNED_MULTILANG_PY", "multilang_py" )   # Python round 2: python_tune/, python_devA/ (python_devB/ is never read here)

def fnv( s ):
    h = 0xcbf29ce484222325
    for b in s.encode(): h = ( ( h ^ b ) * 0x100000001b3 ) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h

def parse( fp, gfn, gfile, spans ):
    """one dump file -> the instance's row fields (None when the file has no rows)"""
    with gzip.open( fp, "rt", encoding="utf-8" ) if fp.endswith( ".gz" ) else open( fp, encoding="utf-8" ) as fh:
        L = [ l.rstrip( "\n" ).split( "\t" ) for l in fh if not l.startswith( "#" ) ]
    hdr, body = L[0], L[1:]
    if not body: return None
    nid = hdr.index( "gen" ) + 1
    si = hdr.index( "score" )
    body.sort( key=lambda c: int( c[7] ) )
    g, gf = set( gfn ), set( gfile )
    gold_at, mid, y = {}, [], []
    for k, c in enumerate( body ):
        path, line = c[2], int( c[6] )
        f = path + ":" + qual( path, c[3], c[4] )
        gid = f if f in g else spans.get( ( path, line ) )
        if gid is not None and gid not in gold_at: gold_at[gid] = k
        if k < KEEP:
            mid.append( gid or f ); y.append( 2 if gid is not None else ( 1 if path in gf else 0 ) )
    top = body[:KEEP]
    return dict( chars=len( body[0][0].encode() ), names=hdr[nid:],
                 X=np.array( [ c[nid:] for c in top ], dtype=np.float32 ), y=np.array( y, dtype=np.int8 ),
                 head=np.array( [ float( c[si] ) > 0 for c in top ] ), train=np.array( [ ( int( c[8] ) & 1 ) == 1 for c in top ] ),
                 rank=np.array( [ int( c[7] ) for c in top ], dtype=np.int32 ), mid=mid, path=[ c[2] for c in top ], gold_at=gold_at )

def memo( name, build ):
    """POOL_WORK/ltr/inst_<name>.pkl if it exists, else build() written there (by rename)"""
    p = os.path.join( LTR_WORK, f"inst_{name}.pkl" )
    if os.path.exists( p ): return pickle.load( open( p, "rb" ) )
    res = build()
    os.makedirs( LTR_WORK, exist_ok=True )
    pickle.dump( res, open( p + ".tmp", "wb" ), protocol=4 ); os.replace( p + ".tmp", p )
    return res

def load_mined( name, sources, lang, q="qfull" ):
    """mined-format instances (bench/learned/multilang's dump layout): sources = [(dir, splits, rows file)], each split read from
    <dir>/<split>_ids.txt; lang tags the instances (the language weight and the per-language rows)"""
    return memo( name, lambda: _mined( sources, lang, q ) )

def _mined( sources, lang, q ):
    split, rows, home = {}, {}, {}
    for D, splits, rows_file in sources:
        for s in splits:
            for l in open( os.path.join( D, f"{s}_ids.txt" ) ):
                if l.strip(): split[l.strip()] = s; home[l.strip()] = D
        rows.update( { r["instance_id"]: r for r in json.load( open( os.path.join( D, rows_file ) ) ) } )
    out, names, miss = [], None, collections.Counter()
    for iid in sorted( split ):
        D = home[iid]
        d = json.load( open( os.path.join( D, "dump", iid + ".json" ) ) )
        if d.get( "status" ) != "ok": miss["not-ok"] += 1; continue
        qq = q
        run = d["runs"][q]
        if "same_as" in run: qq = run["same_as"]; run = d["runs"][qq]
        if not run.get( "ltr_files" ): miss["no-ltr-dump"] += 1; continue
        fp = os.path.join( D, "feat", f"ltr_{qq}", run["ltr_files"][0] + ".gz" )
        if not os.path.exists( fp ): miss["ltr-file-missing"] += 1; continue
        r = rows[iid]
        gfn, gfile = gold_of( r["edit_functions"] )
        spans = { ( s[0], s[2] ): s[0] + ":" + s[1] for s in r.get( "gold_spans", [] ) }
        inst = parse( fp, gfn, gfile, spans )
        if inst is None: miss["empty-dump"] += 1; continue
        if names is None: names = inst["names"]
        assert inst.pop( "names" ) == names, fp
        out.append( dict( iid=iid, lang=lang, repo=d["repo"], split=split[iid], gfn=gfn, gfile=gfile, **inst ) )
    return dict( names=names, inst=out, miss=dict( miss ) )

def load_lang( lang ):
    return load_mined( lang, [ ( os.path.join( ML, lang ), ( "tune", "devA", "devB" ), f"rows_{lang}.json" ) ], lang )

def load_py2():
    """Python round 2 (mined like the nine, its own repos): tune and dev-A only; its dev-B directory is not read here"""
    return load_mined( "py2", [ ( os.path.join( ML_PY, "python_tune" ), ( "tune", ), "rows_python_tune.json" ),
                                ( os.path.join( ML_PY, "python_devA" ), ( "devA", ), "rows_python_devA.json" ) ], "python" )

def load_py():
    return memo( "python", _py )

def _py():
    rows = json.load( open( LP.TUNE_ROWS ) )
    out, names, miss = [], None, collections.Counter()
    for r in sorted( rows, key=lambda r: r["instance_id"] ):
        iid = r["instance_id"]
        query = " ".join( r.get( "problem_statement", "" ).split() )
        fp = os.path.join( PY_DUMP, fnv( query + "\0" + iid.replace( "/", "__" ) + ".rich.ripwirecache" ) + ".tsv" )
        if not os.path.exists( fp ) and os.path.exists( fp + ".gz" ): fp += ".gz"
        if not os.path.exists( fp ): miss["no-ltr-dump"] += 1; continue
        gfn, gfile = gold_of( r["edit_functions"] )
        inst = parse( fp, gfn, gfile, {} )
        if inst is None: miss["empty-dump"] += 1; continue
        if names is None: names = inst["names"]
        assert inst.pop( "names" ) == names, fp
        out.append( dict( iid=iid, lang="python", repo=r["repo"], split="tune", gfn=gfn, gfile=gfile, **inst ) )
    return dict( names=names, inst=out, miss=dict( miss ) )

def load_py2b():
    """Python round 2's dev-B: read only by the one frozen dev-B look (LTR_FROZEN.json)"""
    return load_mined( "py2b", [ ( os.path.join( ML_PY, "python_devB" ), ( "devB", ), "rows_python_devB.json" ) ], "python" )

def load( lang ):
    """lang: a mined language, python (the research tune set) or py2 (Python round 2, tagged python)"""
    if lang == "py2b": return load_py2b()
    return load_py() if lang == "python" else ( load_py2() if lang == "py2" else load_lang( lang ) )

if __name__ == "__main__":
    for a in sys.argv[1:]:
        R = load( a )
        I = R["inst"]
        sp = collections.Counter( i["split"] for i in I )
        ing = sum( 1 for i in I if i["gfn"] and len( i["gold_at"] ) == len( i["gfn"] ) )
        print( f"{a}: {len( I )} instances {dict( sp )}; every gold function in the pool: {ing}; missing {R['miss']}", flush=True )
