#!/usr/bin/env python3
# pool_spans.py — function spans (path, line) -> last line, per instance, for the nesting columns (pool_feats nested / n_inner).
#   mined languages: ripwire's OWN spans from the same pair's LTR dump (feat/ltr_<q>/<key>.tsv.gz: line + round(expm1(loc_log)) - 1), for
#                    the rows that dump holds (the LTR candidate pool; a row outside it has no known span)
#   python:          Python's ast at the instance's base commit (`git cat-file --batch` on the clone pool, read-only), every
#                    def / async def of every .py file of the neighbourhood (line = the `def` line, as ripwire reports it)
#   pool_spans.py LANG|python:tune|python:dev ...   -> POOL_WORK/spans_<set>.pkl  {iid: {(path, line): end}}
import os, sys, json, gzip, math, pickle, subprocess, ast, collections
from pool_data import load_lang, load_py, ML, WORK, PY
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "learned", "mine" ) )
from entities import GitReader   # one long-lived `git cat-file --batch` per repo (read-only: cat-file never runs gc)

from pool_data import LP
REPOS = LP.REPOS   # the clone pool the mined Python sets check out from (read-only: git cat-file only)

def lang_spans( lang, q="qfull" ):
    R = load_lang( lang )
    return { i["iid"]: pair_ltr_spans( os.path.join( ML, lang ), i["iid"], q ) for i in R["inst"] if i["X"] is not None }

def pair_ltr_spans( d, iid, q="qfull" ):
    """the spans of one mined pair (source directory D) from its own LTR dump files of query Q (or the query it reuses)"""
    dump = json.load( open( os.path.join( d, "dump", iid + ".json" ) ) )
    r, qq = dump["runs"][q], q
    if "same_as" in r: qq = r["same_as"]; r = dump["runs"][qq]
    sp = {}
    for lf in r.get( "ltr_files", [] ):
        fp = os.path.join( d, "feat", "ltr_" + qq, lf + ".gz" )
        if os.path.exists( fp ): sp.update( ltr_file_spans( fp ) )
    return sp

def ltr_file_spans( fp ):
    """one LTR dump file -> {(path, line): last line} (line + round(expm1(loc_log)) - 1)"""
    with gzip.open( fp, "rt" ) as fh:
        L = [ l.rstrip( "\n" ).split( "\t" ) for l in fh if not l.startswith( "#" ) ]
    h = L[0]; pi, li, lo = h.index( "path" ), h.index( "line" ), h.index( "loc_log" )
    return { ( x[pi], int( x[li] ) ): int( x[li] ) + round( math.expm1( float( x[lo] ) ) ) - 1 for x in L[1:] }

def py_file_spans( src ):
    try: tree = ast.parse( src )
    except Exception: return None
    return { n.lineno: n.end_lineno for n in ast.walk( tree ) if isinstance( n, ( ast.FunctionDef, ast.AsyncFunctionDef ) ) }

def blob_spans( cat, base, paths, miss ):
    """every def / async def of the .py files among PATHS at BASE (cat: a GitReader) -> {(path, line): last line}; misses counted"""
    sp = {}
    for p in sorted( x for x in paths if x.endswith( ".py" ) ):
        data = cat.blob( f"{base}:{p}" )
        if data is None: miss["no-file"] += 1; continue
        fs = py_file_spans( data )
        if fs is None: miss["no-parse"] += 1; continue
        for l, e in fs.items(): sp[( p, l )] = e
    return sp

def python_spans( which ):
    R = load_py( which )
    rows = { r["instance_id"]: r for r in json.load( open( PY[which]["rows"] ) ) }
    by_repo = collections.defaultdict( list )
    for i in R["inst"]:
        if i["X"] is not None: by_repo[i["repo"]].append( i )
    out, miss = {}, collections.Counter()
    for repo in sorted( by_repo ):
        rd = os.path.join( REPOS, repo.replace( "/", "__" ) )
        if not os.path.isdir( rd ): miss["no-repo"] += len( by_repo[repo] ); continue
        cat = GitReader( rd )
        for i in by_repo[repo]:
            out[i["iid"]] = blob_spans( cat, rows[i["iid"]]["base_commit"], { k[0] for k in i["key"] }, miss )
        cat.close()
    print( f"# python:{which}: {len( out )} instances; miss {dict( miss )}", flush=True )
    return out

if __name__ == "__main__":
    for a in sys.argv[1:]:
        sp = python_spans( a.split( ":", 1 )[1] ) if a.startswith( "python:" ) else lang_spans( a )
        tag = a.replace( ":", "_" )
        pickle.dump( sp, open( os.path.join( WORK, f"spans_{tag}.pkl" ), "wb" ), protocol=4 )
        # coverage: neighbourhood rows with a known span
        R = load_py( a.split( ":", 1 )[1] ) if a.startswith( "python:" ) else load_lang( a )
        n = k = 0
        for i in R["inst"]:
            if i["X"] is None: continue
            s = sp.get( i["iid"], {} )
            for p, l, _ in i["key"]: n += 1; k += ( p, l ) in s
        print( f"{a}: span known for {100.0 * k / max( n, 1 ):.1f}% of neighbourhood rows", flush=True )
