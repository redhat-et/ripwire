#!/usr/bin/env python3
# ifm_title.py — title_cover as the binary computes it (src/stage2title.h), on ifm_signals.py's own functions. Standard library only.
# One rule differs from ifm_signals.parts: a row's qualified name is always its scope and name. ifm_signals took it from the printed
# canonical id, and when that id names ANOTHER file (a duplicate definition; 0.04% of mined tune rows, 10 of 1,920 sampled tune
# answers) it used the bare name on Loc-Bench and the whole id elsewhere. The binary has no such split.
#   ifm_title.py gate TASK_FILE CANDIDATES_XML FEATURES_TSV     the reference for test/stage2titlecheck.sh: per neighbourhood row, the
#                                                               dump's title_cover against this file's, as float32; exit 1 on a mismatch
#   ifm_title.py side OUT.tsv.gz SPLIT [SETS]                   the column for every block row of ifm_screen.py's caches (step C's
#                                                               refit joins it on set, iid, path, line, name)
import sys, os, re, math, struct, collections
import ifm_signals as S

CAND_ROWS = 200   # ifm_screen.compact: the first 200 first-pass rows, plus the block rows

def scope_of( path, name, cid ):
    """the scope the binary's Symbol holds, read back from a printed canonical id `path::scope::name` ('' for a bare id). An id that
    names ANOTHER file (a duplicate definition: same scope and name elsewhere) still carries the scope between its path and name."""
    if cid.startswith( path + "::" ) and cid.endswith( "::" + name ): return cid[len( path ) + 2 : len( cid ) - len( name ) - 2]
    if not cid.endswith( "::" + name ): return ""
    inner = cid[: len( cid ) - len( name ) - 2]
    return inner.split( "::", 1 )[1] if "::" in inner else ""

def bag( path, scope, name ):
    q = name if not scope else scope + "." + name
    if q.endswith( ".__init__" ): q = q[: -len( ".__init__" )]
    segs = path.split( "/" ); dirs, fname = segs[:-1], segs[-1]
    stem = fname.rpartition( "." )[0] if "." in fname else fname
    return { t for part in [ q, stem ] + dirs[-2:] for t in S.subtoks( part ) if S.good( t ) }

def column( task, bags, rows ):
    """title_cover of bags[r] for r in rows, rarity over all bags (float64)"""
    head = S.Issue( task ).head
    w = S.idf( bags )
    return [ S.share( bags[r], w, head.has ) for r in rows ]

def f32( v ): return struct.unpack( "<f", struct.pack( "<f", v ) )[0]

def gate( task_file, cand_xml, feat_tsv ):
    import xml.etree.ElementTree as ET
    task = open( task_file, encoding="utf-8" ).read()
    cands = [ ( c.get( "p" ), int( c.get( "l" ) ), c.get( "n" ), c.get( "id" ) ) for c in ET.parse( cand_xml ).getroot().iter( "cand" ) ]
    lines = [ l.rstrip( "\n" ).split( "\t" ) for l in open( feat_tsv, encoding="utf-8" ) if not l.startswith( "#" ) ]
    hdr, body = lines[0], lines[1:]
    col = hdr.index( "title_cover" )
    pos = collections.defaultdict( list )
    for j, c in enumerate( cands ): pos[c[:3]].append( j )
    keep, blk, used = set( range( min( CAND_ROWS, len( cands ) ) ) ), [], set()
    for r in body:
        j = next( ( j for j in pos.get( ( r[1], int( r[2] ), r[4] ), () ) if j not in used ), None )
        if j is None: print( f"no candidate row for neighbourhood row {r[1]}:{r[2]} {r[4]}" ); return 1
        used.add( j ); blk.append( j )
    keep |= used; order = sorted( keep ); at = { j: k for k, j in enumerate( order ) }
    bags = [ bag( cands[j][0], scope_of( cands[j][0], cands[j][2], cands[j][3] ), cands[j][2] ) for j in order ]
    ref = column( task, bags, [ at[j] for j in blk ] )
    bad = 0
    for r, v in zip( body, ref ):
        got = f32( float( r[col] ) )   # the dump prints a float32's shortest decimal: read it back as that float32
        if got != f32( v ):
            bad += 1; print( f"mismatch {r[1]}:{r[2]} {r[4]}: binary {got!r}, reference {f32( v )!r}" )
    nz = sum( 1 for v in ref if v > 0 )
    print( f"rows={len( body )} candidates={len( order )} nonzero={nz} one={sum( 1 for v in ref if v == 1.0 )} mismatches={bad}" )
    return 1 if bad else 0

def answer_column( task, ext, keys ):
    """(key, value or None) per block row key: candidates = the first CAND_ROWS ext rows and every block row found in ext, as the binary's
    (a block row the dump's ext rule left out has no canonical id here: None)"""
    pos = collections.defaultdict( list )
    for j, x in enumerate( ext ): pos[( x[1], x[6], x[2] )].append( j )
    used, blk = set(), []
    for k in keys:
        j = next( ( j for j in pos.get( tuple( k ), () ) if j not in used ), None )
        if j is not None: used.add( j )
        blk.append( j )
    order = sorted( set( range( min( CAND_ROWS, len( ext ) ) ) ) | used ); at = { j: n for n, j in enumerate( order ) }
    bags = [ bag( ext[j][1], scope_of( ext[j][1], ext[j][2], ext[j][3] ), ext[j][2] ) for j in order ]
    vals = iter( column( task, bags, [ at[j] for j in blk if j is not None ] ) )
    return [ ( k, next( vals ) if j is not None else None ) for k, j in zip( keys, blk ) ]

def side( out, split, sets ):
    """every block row of ifm_screen.py's caches; an answer whose block the cache could not match whole (its ext cut at 3,000 rows) is
    recomputed from the re-dump's full ext"""
    import gzip, json, pickle
    import ifm_data as D
    W = os.environ["IFM_WORK"]; n = nan = redone = 0
    files = [ os.path.join( W, "cache", f"{split}_{s}.pkl" ) for s in sets ]
    if split == "tune" and "lb_tune" in sets: files[sets.index( "lb_tune" )] = os.path.join( W, "lbtune", "cache", "tune_lb_tune.pkl" )
    with gzip.open( out, "wt" ) as fh:
        fh.write( "# ifm_title.py side: title_cover per stage-2 block row (src/stage2title.h's rule); nan = a row the dump's ext never listed\n"
                  "set\tiid\tpath\tline\tname\ttitle_cover\n" )
        for f in files:
            if not os.path.exists( f ):
                print( f"# no cache {f}: that set has no {split} rows in the re-dump" ); continue
            for inst in pickle.load( open( f, "rb" ) ):
                if inst["key"] is None: continue
                ext = inst["ext"]
                if any( j is None for j in inst["blk"] ):
                    e = json.load( gzip.open( os.path.join( D.OUT, inst["set"], inst["iid"].replace( "/", "__" ) + ".json.gz" ), "rt" ) )
                    ext = e["configs"][D.CFG]["ext"]; redone += 1
                for ( p, l, nm ), v in answer_column( inst["task"], ext, inst["key"] ):
                    fh.write( f"{inst['set']}\t{inst['iid']}\t{p}\t{l}\t{nm}\t{'nan' if v is None else repr( f32( v ) )}\n" )
                    n += 1; nan += v is None
    print( f"# {n} block rows ({nan} nan; {redone} answers recomputed from the full ext) -> {out}" )

if __name__ == "__main__":
    if sys.argv[1] == "gate": sys.exit( gate( *sys.argv[2:5] ) )
    if sys.argv[1] == "side": side( sys.argv[2], sys.argv[3], sys.argv[4].split( "," ) )
