#!/usr/bin/env python3
# bench/stage2/train.py — fit the learned stage-2 table (src/forstage2learn.h, RIPWIRE_STAGE2_MODEL) on the binary's OWN feature dumps
# (RIPWIRE_STAGE2_FEATURES=<file>, one file per instance), out of fold, so train and serve read the very same numbers.
#   train.py FEATDIR EXT.json ROWS.json OUTDIR [--trees=100] [--depth=3] [--minleaf=50] [--lr=0.1] [--features=22]
# --features: the dump's first N columns are the table's (22 = the shipped recipe, which a v1, v2 or v3 dump reproduces; 30 = every
# column of a ripwire.stage2_features/v2 dump, the structure columns included; 31 = a v3 dump, title_cover included).
# Labels: a dump row is positive when path:qual(canon) is a strict gold function of the instance (LocAgent edit_functions, lbscore.py's
# gold_of / qual); the canon comes from the same run's deep rows (EXT.json) matched by (path, line). Folds: repo-grouped,
# sha256("fn073-cv\0" + repo) % 5 — the staircase's folds. Writes OUTDIR/fold_{k}.txt (trained on the other four folds), OUTDIR/all.txt
# (every fold), OUTDIR/models.json {instance_id: its out-of-fold model} for EVAL_S2MODELS, and checks that the C++ walk (fixed point, in
# Python here) ranks every training query exactly as numpy's float predict does up to fixed-point ties.
import sys, os, json, glob, hashlib, struct, collections, time
import numpy as np
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "ltr" ) )   # bench/ltr: lambdamart.py, lbscore.py
from lambdamart import LambdaMART
from stage2table import flat, write_table
import lbscore

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
FEATDIR, EXT, ROWS, OUT = ARGS
NT, DEPTH, MINLEAF, LR = int( OPT.get( "trees", 100 ) ), int( OPT.get( "depth", 3 ) ), int( OPT.get( "minleaf", 50 ) ), float( OPT.get( "lr", 0.1 ) )
NF = int( OPT.get( "features", 22 ) )
os.environ["COMPARE_ROWS"] = ROWS
lbscore.ROWS = ROWS
rows = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }
ext = json.load( open( EXT ) )
os.makedirs( OUT, exist_ok=True )
T0 = time.time()

def fold_of( iid ): return int( hashlib.sha256( ( "fn073-cv\0" + rows[iid]["repo"] ).encode() ).hexdigest(), 16 ) % 5

names, data = None, {}
miss = collections.Counter()
for fp in sorted( glob.glob( os.path.join( FEATDIR, "*.tsv" ) ) ):
    iid = os.path.basename( fp )[:-4].replace( "__", "/", 0 )
    iid = next( ( k for k in ( iid, iid.replace( "__", "/" ) ) if k in rows ), None )
    if iid is None or iid not in ext: miss["no-row"] += 1; continue
    lines = [ l.rstrip( "\n" ).split( "\t" ) for l in open( fp ) if not l.startswith( "#" ) ]
    hdr, body = lines[0], lines[1:]
    if names is None: names = hdr[5:5 + NF]
    assert hdr[5:5 + NF] == names and len( names ) == NF, fp
    canon = { ( r[1], r[6] ): r[3] for r in ext[iid]["rows"] }          # (path, line) -> canon
    _, _, gfn = lbscore.gold_of( iid ); g = set( gfn )
    X, y, key = [], [], []
    for r in body:
        path, line, name = r[1], int( r[2] ), r[4]
        c = canon.get( ( path, line ) )
        if c is None: miss["no-canon"] += 1
        q = lbscore.qual( path, name, c if c is not None else name )
        y.append( 1 if path + ":" + q in g else 0 ); key.append( path + ":" + q )
        X.append( [ float( v ) for v in r[5:5 + NF] ] )
    data[iid] = ( np.array( X, dtype=np.float32 ), np.array( y, dtype=np.int64 ) )
print( f"# {len( data )} instances, {sum( len( v[1] ) for v in data.values() )} rows, {sum( int( v[1].sum() ) for v in data.values() )} positives; "
       f"{sum( 1 for v in data.values() if v[1].sum() > 0 )} instances with a positive; misses {dict( miss )}; features {len( names )}", flush=True )

def fit( iids ):
    use = [ i for i in iids if data[i][1].sum() > 0 ]
    X = np.concatenate( [ data[i][0] for i in use ] ); y = np.concatenate( [ data[i][1] for i in use ] )
    q = np.concatenate( [ np.full( len( data[i][1] ), n ) for n, i in enumerate( use ) ] )
    return LambdaMART( n_trees=NT, max_depth=DEPTH, lr=LR, min_leaf=MINLEAF, gains=( 0.0, 1.0 ), trunc=30 ).fit( X, y, q )

def write( m, path ): write_table( m, len( names ), path )

def cpp_predict( fl, X ):
    feat, thr, left, right, leaves, roots = fl
    thrf = np.array( [ struct.unpack( "<f", struct.pack( "<I", t ) )[0] for t in thr ], dtype=np.float32 )
    out = np.zeros( len( X ), dtype=np.int64 )
    for r in roots:
        k = np.full( len( X ), r, dtype=np.int64 )
        while ( k >= 0 ).any():
            a = k >= 0; kk = k[a]
            k[a] = np.where( X[a, np.array( feat )[kk]] <= thrf[kk], np.array( left )[kk], np.array( right )[kk] )
        out += np.array( leaves, dtype=np.int64 )[-1 - k]
    return out

ids = sorted( data ); models = {}; splits = collections.Counter(); worst = 0
for k in range( 5 ):
    tr = [ i for i in ids if fold_of( i ) != k ]
    t0 = time.time(); m = fit( tr )
    path = os.path.join( OUT, f"fold_{k}.txt" ); write( m, path )
    for t in m.trees:
        for f in t.feature: splits[names[f]] += 1
    fl = flat( m )
    for i in ids:
        if fold_of( i ) != k: continue
        models[i] = path
        X = data[i][0]; a = m.predict( X ); b = cpp_predict( fl, X )
        oa = np.lexsort( ( np.arange( len( a ) ), -a ) ); ob = np.lexsort( ( np.arange( len( b ) ), -b ) )
        worst = max( worst, int( ( oa[:20] != ob[:20] ).sum() ) )
    print( f"# fold {k}: {len( tr )} training instances, trained in {time.time() - t0:.0f}s -> {path}", flush=True )
write( fit( ids ), os.path.join( OUT, "all.txt" ) )
json.dump( models, open( os.path.join( OUT, "models.json" ), "w" ), indent=0 )
tot = sum( splits.values() )
print( "# split share: " + ", ".join( f"{n} {100 * c / tot:.1f}%" for n, c in splits.most_common() ) )
print( f"# fixed-point vs float order: at most {worst} of the top 20 places differ in any instance (ties only expected)" )
print( f"# done in {time.time() - T0:.0f}s" )
