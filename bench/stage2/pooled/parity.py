#!/usr/bin/env python3
# parity.py — the binary's structure columns (src/forstage2learn.h stage2StructureColumns, dump schema v2) against pool_feats.py's offline
# definitions, on real repositories. For each repo: one default --for run with RIPWIRE_STAGE2_FEATURES (the binary's own 30 columns) and
# one RIPWIRE_LTR=0 RIPWIRE_STAGE2=0 run with RIPWIRE_LTR_FEATURES (ripwire's own spans, as pool_spans.py reads them for the mined
# languages). pool_feats recomputes the 8 columns from the dump's rows; the twin columns need no span and are compared on every row; nested
# and n_inner only on rows of files whose every fn/method row has a known span (offline spans are a floor of the binary's).
#   parity.py BIN TASK REPO...
import sys, os, glob, gzip, math, subprocess, tempfile
import numpy as np
import pool_feats as PF
from pool_data import read_feat

BIN, TASK, REPOS = sys.argv[1], sys.argv[2], sys.argv[3:]
NEW = [ "nested", "n_inner", "twin_files", "twin_otherdir", "twin_bigger", "decl_def_elsewhere", "file_twin_share", "file_twin_files" ]
SPAN = { "nested", "n_inner" }
tot = { c: [ 0, 0, 0 ] for c in NEW }
for repo in REPOS:
    with tempfile.TemporaryDirectory() as td:
        env = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }
        r1 = subprocess.run( [ BIN, repo, f"--for={TASK}", "--no-cache" ], env=dict( env, RIPWIRE_STAGE2_FEATURES=td + "/s2.tsv" ), capture_output=True, text=True )
        os.makedirs( td + "/ltr" )
        r2 = subprocess.run( [ BIN, repo, f"--for={TASK}", "--no-cache", "--top-k=200", "--format=candidates" ],
                             env=dict( env, RIPWIRE_LTR="0", RIPWIRE_STAGE2="0", RIPWIRE_LTR_FEATURES=td + "/ltr/" ), capture_output=True, text=True )
        bad_run = next( ( ( w, r ) for w, r in ( ( "stage-2 run", r1 ), ( "span run", r2 ) ) if r.returncode != 0 ), None )
        if bad_run:   # an empty span map would drop every fn-bearing file from the nested / n_inner comparison and still read "equal"
            print( f"{repo}: {bad_run[0]} failed rc={bad_run[1].returncode}: {bad_run[1].stderr.strip()[-300:]}" ); continue
        if not os.path.exists( td + "/s2.tsv" ): print( f"{repo}: no stage-2 dump" ); continue
        names, X, key, kind = read_feat( td + "/s2.tsv" )
        span = {}
        for fp in glob.glob( td + "/ltr/*" ):
            op = gzip.open if fp.endswith( ".gz" ) else open
            with op( fp, "rt" ) as fh:
                L = [ l.rstrip( "\n" ).split( "\t" ) for l in fh if not l.startswith( "#" ) ]
            h = L[0]; pi, li, lo = h.index( "path" ), h.index( "line" ), h.index( "loc_log" )
            for x in L[1:]: span[( x[pi], int( x[li] ) )] = int( x[li] ) + round( math.expm1( float( x[lo] ) ) ) - 1
        inst = dict( iid=repo, lang="parity", X=X[:, :22], key=key, kind=kind, task=TASK )
        PF._SPANS["parity"] = { repo: span }
        off = PF.columns( inst, NEW )
        full = {}   # file -> every fn/method row's span known
        for ( p, l, n ), k in zip( key, kind ):
            if k in PF.FNK: full[p] = full.get( p, True ) and ( p, l ) in span
        bad = []
        for j, c in enumerate( NEW ):
            b = X[:, names.index( c )]
            use = [ r for r in range( len( key ) ) if c not in SPAN or full.get( key[r][0], True ) ]
            eq = sum( 1 for r in use if b[r] == off[r, j] )
            tot[c][0] += eq; tot[c][1] += len( use ); tot[c][2] += sum( 1 for r in use if b[r] != 0 )
            if eq != len( use ): bad.append( f"{c} {eq}/{len( use )}" )
        print( f"{os.path.basename( repo )}: {len( key )} rows, span-complete files {sum( full.values() )}/{len( full )}; "
               + ( "all columns equal" if not bad else "DIFFER: " + ", ".join( bad ) ), flush=True )
print( "total (equal/compared, nonzero): " + ", ".join( f"{c} {e}/{n} nz={z}" for c, ( e, n, z ) in tot.items() ) )
