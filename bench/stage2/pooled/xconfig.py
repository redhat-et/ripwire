#!/usr/bin/env python3
# xconfig.py — two re-dump configs' stage-2 tables against each other on ABSOLUTE metrics, paired by instance (bench/learned/TRAINING.md,
# the re-dump's decision rule, step 2): the configs' base orders differ, so each table is scored on its own config's dumps and the
# pairs are matched by language and instance id.
#   xconfig.py A.json:TABLE_A B.json:TABLE_B [--split=devA] [--langs=...]
# A.json / B.json: screen.py --inst output (each from its own --redump=OUT:CFG); TABLE_*: the table path as screen.py was given it, or
# "off". Prints, per language and pooled over the nine mined languages, B vs A (pool_eval.paired), then the macro objective of each
# (the mean over languages of (fn@5 + fn@10) / 2, as train_pool.py, but absolute) and B - A with a stratified repo-clustered bootstrap
# (B = 2000, seed 20261210: each language's repositories redrawn on their own, every language weighted equally).
import sys, json, random
import numpy as np
from pool_eval import paired, fmt

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
SPLIT = OPT.get( "split", "devA" )

def side( arg ):
    f, _, t = arg.rpartition( ":" )
    D = json.load( open( f ) ); key = "off" if t == "off" else t
    assert key == "off" or key in D["tables"], ( t, D["tables"] )
    return D, { i: v[key] for i, v in D["inst"].items() if v["split"] == SPLIT }

DA, A = side( ARGS[0] ); DB, B = side( ARGS[1] )
ids = sorted( set( A ) & set( B ) )
print( f"# {ARGS[0]} vs {ARGS[1]} on {SPLIT}: {len( ids )} paired instances ({len( A )} / {len( B )})" )
meta = { i: DA["inst"][i] for i in ids }
for i in ids: assert meta[i]["repo"] == DB["inst"][i]["repo"], i
repo = { i: meta[i]["repo"] for i in ids }
langs = OPT.get( "langs", ",".join( sorted( { m["lang"] for m in meta.values() } ) ) ).split( "," )
print( "| set | metric | n | A | B | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
for l in langs + [ "9 langs" ]:
    sel = [ i for i in ids if ( meta[i]["lang"] == l if l != "9 langs" else meta[i]["lang"] != "python" ) ]
    if sel: print( fmt( f"{l} {SPLIT} B vs A", paired( A, B, repo, sel ) ) )

def obj( m ): return ( float( m["fn@5"] ) + float( m["fn@10"] ) ) / 2
rnd = random.Random( 20261210 ); NB = 2000
per = {}
for l in langs:
    sel = [ i for i in ids if meta[i]["lang"] == l and A[i]["fn@5"] is not None ]
    by = {}
    for i in sel: by.setdefault( repo[i], [] ).append( i )
    rs = sorted( by )
    n = np.array( [ len( by[r] ) for r in rs ], dtype=float )
    sa = np.array( [ sum( obj( A[i] ) for i in by[r] ) for r in rs ] ); sb = np.array( [ sum( obj( B[i] ) for i in by[r] ) for r in rs ] )
    cnt = np.zeros( ( NB, len( rs ) ) )
    for t in range( NB ):
        for _ in rs: cnt[t, rnd.randrange( len( rs ) )] += 1
    per[l] = ( 100.0 * sa.sum() / n.sum(), 100.0 * sb.sum() / n.sum(), 100.0 * ( cnt @ sa ) / ( cnt @ n ), 100.0 * ( cnt @ sb ) / ( cnt @ n ) )
ma = np.mean( [ per[l][0] for l in langs ] ); mb = np.mean( [ per[l][1] for l in langs ] )
d = sorted( ( np.mean( [ per[l][3] for l in langs ], axis=0 ) - np.mean( [ per[l][2] for l in langs ], axis=0 ) ).tolist() )
print( "\n| language | A obj | B obj | B - A |\n|---|---|---|---|" )
for l in langs: print( f"| {l} | {per[l][0]:.2f} | {per[l][1]:.2f} | {per[l][1] - per[l][0]:+.2f} |" )
print( f"| macro | {ma:.2f} | {mb:.2f} | {mb - ma:+.2f} [{d[int( 0.025 * NB )]:+.2f}, {d[int( 0.975 * NB ) - 1]:+.2f}] |" )
