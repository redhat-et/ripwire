#!/usr/bin/env python3
# bench/stage2/lcurve.py FEATDIR EXT.json ROWS.json — learning curve for the learned stage 2: train on 25/50/75/100% of each training fold's instances (3 seeds below 100%), score the
# held-out fold on the binary's own dumps. Proxy metric: an instance is a hit when ALL its gold functions sit in the model's top 10 of
# stage 2's candidate set (gold outside the set = miss at every fraction). Reference: the set in its input order (neglogplace desc).
import sys, os, json, glob, hashlib, collections, time, random
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "ltr" ) )
from lambdamart import LambdaMART
import lbscore
FEATDIR, EXT, ROWS = sys.argv[1:4]
os.environ["COMPARE_ROWS"] = ROWS; lbscore.ROWS = ROWS
rows = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }
ext = json.load( open( EXT ) )
def fold_of( iid ): return int( hashlib.sha256( ( "fn073-cv\0" + rows[iid]["repo"] ).encode() ).hexdigest(), 16 ) % 5
names, data = None, {}
for fp in sorted( glob.glob( os.path.join( FEATDIR, "*.tsv" ) ) ):
    b = os.path.basename( fp )[:-4]
    iid = next( ( k for k in ( b, b.replace( "__", "/" ) ) if k in rows ), None )
    if iid is None or iid not in ext: continue
    lines = [ l.rstrip( "\n" ).split( "\t" ) for l in open( fp ) if not l.startswith( "#" ) ]
    hdr, body = lines[0], lines[1:]
    names = names or hdr[5:]
    canon = { ( r[1], r[6] ): r[3] for r in ext[iid]["rows"] }
    _, _, gfn = lbscore.gold_of( iid ); g = set( gfn )
    X, y, keys = [], [], []
    for r in body:
        c = canon.get( ( r[1], int( r[2] ) ) )
        k = r[1] + ":" + lbscore.qual( r[1], r[4], c if c is not None else r[4] )
        y.append( 1 if k in g else 0 ); keys.append( k ); X.append( [ float( v ) for v in r[5:] ] )
    data[iid] = ( np.array( X, dtype=np.float32 ), np.array( y, dtype=np.int64 ), keys, g )
ids = sorted( data ); NL = names.index( "neglogplace" )
def hit( i, score ):
    X, y, keys, g = data[i]
    o = np.lexsort( ( np.arange( len( score ) ), -score ) )[:10]
    return set( keys[j] for j in o ) >= g if g else False
def fit( iids ):
    use = [ i for i in iids if data[i][1].sum() > 0 ]
    X = np.concatenate( [ data[i][0] for i in use ] ); y = np.concatenate( [ data[i][1] for i in use ] )
    q = np.concatenate( [ np.full( len( data[i][1] ), n ) for n, i in enumerate( use ) ] )
    return LambdaMART( n_trees=100, max_depth=3, lr=0.1, min_leaf=50, gains=( 0.0, 1.0 ), trunc=30 ).fit( X, y, q )
reach = sum( 1 for i in ids if data[i][3] and set( data[i][2] ) >= data[i][3] )
base = sum( hit( i, data[i][0][:, NL] ) for i in ids )
print( f"# {len( ids )} instances; all gold inside the candidate set: {reach} ({100*reach/len(ids):.1f}%); input order top-10 hit {100*base/len(ids):.2f}%", flush=True )
T0 = time.time()
for frac in ( 0.25, 0.5, 0.75, 1.0 ):
    seeds = ( 0, ) if frac == 1.0 else ( 0, 1, 2 )
    per = []
    for s in seeds:
        h = 0
        for k in range( 5 ):
            tr = [ i for i in ids if fold_of( i ) != k ]
            rnd = random.Random( 1000 * s + k ); rnd.shuffle( tr ); tr = sorted( tr[:int( round( frac * len( tr ) ) )] )
            m = fit( tr )
            h += sum( hit( i, m.predict( data[i][0] ) ) for i in ids if fold_of( i ) == k )
        per.append( 100 * h / len( ids ) )
        print( f"#   frac {frac} seed {s}: {per[-1]:.2f}%  ({time.time()-T0:.0f}s)", flush=True )
    print( f"frac {frac:.2f} (~{int(frac*0.8*len(ids))} training instances): top-10 hit {np.mean( per ):.2f}% (seeds {', '.join( f'{p:.2f}' for p in per )})", flush=True )
print( "exit=0" )
