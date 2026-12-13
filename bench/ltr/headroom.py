#!/usr/bin/env python3
# headroom.py — candidate recall at depth from a build_dataset.py .npz: the share of instances whose ALL gold functions (LocAgent fn
# gold, qualified like lbscore) / ALL gold files sit within the candidate set, for the ranked head cut at depth D, and for the head
# plus every generated row (callees/callers of the top-20 rows, class siblings, every def of the top-10 files).
#   headroom.py <data.npz>
import json, sys, os
import numpy as np
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import lbscore

D = np.load( sys.argv[1] )
y, qid, rank, gen, path, name, canon = D["y"], D["qid"], D["rank"], D["gen"], D["path"], D["name"], D["canon"]
meta = json.loads( str( D["meta"] ) )
depths = ( 10, 50, 200, 300, 500, 1000 )
res = { k: [] for k in [ f"fn_head@{d}" for d in depths ] + [ f"fn_head+gen@{d}" for d in depths ] + [ f"file_head@{d}" for d in depths ] + [ f"file_head+gen@{d}" for d in depths ] }
setsize = { d: [] for d in depths }
starts = np.r_[0, np.nonzero( np.diff( qid ) )[0] + 1]; ends = np.r_[starts[1:], len( qid )]
for qi, ( a, b ) in enumerate( zip( starts, ends ) ):
    iid = meta[qid[a]]["iid"]
    gfile, _, gfn = lbscore.gold_of( iid )
    keys = [ str( path[i] ) + ":" + lbscore.qual( str( path[i] ), str( name[i] ), str( canon[i] ) ) for i in range( a, b ) ]
    ranked = ( gen[a:b] & 1 ) == 1; extra = ~ranked; r = rank[a:b]
    for d in depths:
        for tag, m in ( ( "head", ranked & ( r <= d ) ), ( "head+gen", ( ranked & ( r <= d ) ) | extra ) ):
            have = { keys[j] for j in np.nonzero( m )[0] }
            files = { str( path[a + j] ) for j in np.nonzero( m )[0] }
            res[f"fn_{tag}@{d}"].append( all( g in have for g in gfn ) )
            res[f"file_{tag}@{d}"].append( all( g in files for g in gfile ) )
            if tag == "head+gen": setsize[d].append( int( m.sum() ) )
n = len( starts )
print( f"n={n} instances; ALL gold in the candidate set" )
print( "| depth D | fn: head top-D | fn: head top-D + generated | file: head top-D | file: head + generated | mean set size (head+gen) |" )
print( "|---|---|---|---|---|---|" )
for d in depths:
    p = lambda k: 100.0 * np.mean( res[k] )
    print( f"| {d} | {p( f'fn_head@{d}' ):.1f}% | {p( f'fn_head+gen@{d}' ):.1f}% | {p( f'file_head@{d}' ):.1f}% | {p( f'file_head+gen@{d}' ):.1f}% | {np.mean( setsize[d] ):.0f} |" )
