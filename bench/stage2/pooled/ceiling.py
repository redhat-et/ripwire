#!/usr/bin/env python3
# ceiling.py — the reranker's ceiling on one split: the share of issues whose EVERY gold function (pool_eval's path:qual match) is
#   block      among the rows stage 2 re-sorts (the neighbourhood: the top 20 rows plus every function of the top 5 files) or already in
#              the first 10 distinct functions of the stage-2-off order: no promote-only reorder of the block can put more into the top 10
#   top@K      within the first K distinct functions of the stage-2-off order (K = 10, 50, 100, 200): what any reorder of that prefix can reach
# Per language, Python included; issues with no gold function are left out. The stage-2-off order is the dump's own export (mined
# languages: run B's 200 rows; Python: the off run's ext rows), so top@200 is also capped by how many rows that export holds (rows= column).
#   ceiling.py [--split=devA] [--json=OUT]
import sys, json
import numpy as np
from pool_data import load_lang, load_py, LANGS, qual

OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
SPLIT = OPT.get( "split", "devA" )
KS = ( 10, 50, 100, 200 )

def fns( rows ):
    out = []
    for p, n, c, l in rows:
        q = p + ":" + qual( p, n, c )
        if q not in out: out.append( q )
    return out

def block( inst ):
    if inst["X"] is None: return set()
    canon = { ( b[0], b[3] ): b for b in inst["base"] }
    return { p + ":" + qual( p, n, canon.get( ( p, l ), ( p, n, n, l ) )[2] ) for p, l, n in inst["key"] }

res = {}
for lang in ( "python", ) + LANGS:
    I = ( load_py( "dev" ) if lang == "python" else load_lang( lang ) )["inst"]
    I = [ i for i in I if i["split"] == SPLIT and i["gfn"] ]
    if not I: continue
    hit = { f"top@{k}": 0 for k in KS }; hit["block"] = 0; nrows = []
    for i in I:
        order = fns( i["base"] ); g = i["gfn"]; nrows.append( len( order ) )
        for k in KS: hit[f"top@{k}"] += all( x in order[:k] for x in g )
        reach = block( i ) | set( order[:10] )
        hit["block"] += all( x in reach for x in g )
    res[lang] = dict( n=len( I ), rows_median=int( np.median( nrows ) ), **{ k: 100.0 * v / len( I ) for k, v in hit.items() } )

print( f"| language | {SPLIT} issues | distinct fns in the off order (median) | block (stage 2) | " + " | ".join( f"top@{k}" for k in KS ) + " |" )
print( "|---|---|---|---|" + "---|" * len( KS ) )
for lang, r in res.items():
    print( f"| {lang} | {r['n']} | {r['rows_median']} | {r['block']:.1f} | " + " | ".join( f"{r[f'top@{k}']:.1f}" for k in KS ) + " |" )
if "json" in OPT: json.dump( res, open( OPT["json"], "w" ), indent=1, sort_keys=True )
