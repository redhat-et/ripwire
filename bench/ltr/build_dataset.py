#!/usr/bin/env python3
# build_dataset.py — join an LTR-FEATURE-DUMP directory (RIPWIRE_LTR_FEATURES=<dir>/, one <fnv1a64(query)>.tsv per --for call) with the
# Loc-Bench gold into one .npz: X (rows x F float32), y (graded: 2 gold function, 1 other row of a gold file, 0 else), qid (row ->
# instance index), plus per-row identity (path, name, canon, rank, gen) for offline scoring, and per-instance primary files / basename
# counts from the SAME run's sidecar.
#   build_dataset.py <dump-dir> <eval-prefix> <ids-file> <out.npz> [rows.json] [--query-chars=N]
# --query-chars must match the harness's --query-chars (EVAL_QUERY_CHARS) of the dump run: the dump file is keyed by the exact task
# text. Default 1200 (the harness default, and the v2 model's queries); the full issue is --query-chars=1000000. A dump file may be
# gzipped (<key>.tsv.gz).
import gzip, json, os, sys
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore

QCHARS = 1200
argv = []
for v in sys.argv[1:]:
    if v.startswith( "--query-chars=" ): QCHARS = int( v.split( "=", 1 )[1] )
    else: argv.append( v )
dump, prefix, ids_file, out = argv[0:4]
if len( argv ) > 4: lbscore.ROWS = argv[4]
rows = lbscore.row_by()
ids = [ l.strip() for l in open( ids_file ) if l.strip() ]
side = json.load( open( prefix + "_sidecar.json" ) )

def fnv( s ):
    h = 0xcbf29ce484222325
    for b in s.encode(): h = ( ( h ^ b ) * 0x100000001b3 ) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h

X, Y, Q = [], [], []
ident = []          # (path, name, canon, rank, gen) per row
meta = []           # per instance: iid, primary files, basename counts, n rows
feat_names = None
missing = []
for qi, iid in enumerate( ids ):
    r = rows[iid]
    ps = r.get( "problem_statement", "" )
    query = " ".join( ps.split() )[:QCHARS]            # the TSV task column: the binary writes the task with its newline as a space
    title, _, body = ps.partition( "\n" )
    title, body = " ".join( title.split() ), " ".join( body.split() )
    titled = ( title + "\n" + body )[:QCHARS] if title and body else query   # run_locbench.py's query for a title-rule binary
    f = None
    for k in ( titled, query ):                         # the dump file is keyed by the exact task bytes: try the titled key, then the legacy one
        g = os.path.join( dump, fnv( k + "\0" + iid.replace( "/", "__" ) + ".rich.ripwirecache" ) + ".tsv" )
        if not os.path.exists( g ) and os.path.exists( g + ".gz" ): g = g + ".gz"
        if os.path.exists( g ): f = g; break
    if f is None: f = g
    if not os.path.exists( f ) or iid not in side: missing.append( iid ); continue
    L = ( gzip.open( f, "rt", encoding="utf-8" ) if f.endswith( ".gz" ) else open( f, encoding="utf-8" ) ).read().split( "\n" )
    hdr = L[1].split( "\t" )
    nid = hdr.index( "gen" ) + 1
    if feat_names is None: feat_names = hdr[nid:]
    assert hdr[nid:] == feat_names
    gfile, gmod, gfn = lbscore.gold_of( iid )
    gfile_set, gfn_set = set( gfile ), set( gfn )
    ar = side[iid]["arms"][0] if side[iid]["arms"] else {}
    primary = sorted( ( ar.get( "primary_file_ranks" ) or {} ).keys() )
    for line in L[2:]:
        if not line: continue
        c = line.split( "\t" )
        assert c[0] == query, ( iid, "task column mismatch" )
        path, name, canon, rank, gen = c[2], c[3], c[4], int( c[7] ), int( c[8] )
        q = lbscore.qual( path, name, canon )
        lab = 2 if path + ":" + q in gfn_set else ( 1 if path in gfile_set else 0 )
        X.append( np.array( c[nid:], dtype=np.float32 ) ); Y.append( lab ); Q.append( len( meta ) )
        ident.append( ( path, name, canon, rank, gen ) )
    meta.append( dict( iid=iid, repo=r["repo"], primary=primary, bcount=side[iid].get( "gold_basename_counts", {} ) ) )
print( f"instances {len( meta )} / {len( ids )}; missing {len( missing )}: {missing[:5]}; rows {len( Y )}; features {len( feat_names or [] )}", file=sys.stderr )
np.savez_compressed( out, X=np.stack( X ), y=np.array( Y, dtype=np.int8 ), qid=np.array( Q, dtype=np.int32 ),
                     path=np.array( [ i[0] for i in ident ] ), name=np.array( [ i[1] for i in ident ] ), canon=np.array( [ i[2] for i in ident ] ),
                     rank=np.array( [ i[3] for i in ident ], dtype=np.int64 ), gen=np.array( [ i[4] for i in ident ], dtype=np.int16 ),
                     feat_names=np.array( feat_names ), meta=np.array( json.dumps( meta ) ), missing=np.array( json.dumps( missing ) ) )
