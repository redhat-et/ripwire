#!/usr/bin/env python3
# train_pool.py — the stage-2 LambdaMART table trained on POOLED tune splits (Python's full-issue tune dump + the nine mined languages'
# tune splits), selected on dev-A only: the dev-A curve is read every --every trees and the table is cut at the best macro objective
# (the mean over the ten languages of (fn@5 + fn@10) / 2, each language weighted equally, so Python's 2,000 issues do not decide it).
#   train_pool.py OUT.txt [--langs=python,c,...] [--trees=300] [--depth=3] [--minleaf=50] [--lr=0.1] [--every=25]
#                 [--pyw=1.0] [--langw=equal|rows] [--extra=COLS] [--family=java,go,...] [--q=qfull]
#                 [--frac=1.0 --seed=0] [--ff=1.0] [--dump-at=100,300,...] [--patience=0] [--redump=OUT:CFG]
# --redump: train and choose on bench/ltr/pooled/redump.py's output for config CFG (redump_data.py), the same splits.
# --frac: train on that share of each language's tune REPOSITORIES (sorted by sha256("pool-frac\0" + seed + "\0" + lang + "/" + repo),
# the first ceil(frac * repos) kept), for the data curve; dev-A is never subsampled. --ff: each tree sees a seeded share of the features.
# --dump-at: also write OUT_t<N>.txt, the first N trees uncut (N <= the trees fitted), for the capacity sweep's size and latency.
# --patience: stop once the dev-A objective has not improved for that many trees (read at the --every points; 0 = fit all --trees).
# --pyw: Python's per-query weight relative to the others; --langw=equal scales every language's queries so each language carries the
# same total weight (Python then x pyw). --extra: comma list of pool_feats columns appended after the 22 (kStage2FeatNames + these, in
# this order). --family: train only on these languages (dev-A objective over them too) — a per-family table.
# Writes OUT.txt (ripwire.stage2_trees/v1, F = 22 + extras, cut at the chosen tree count), OUT.json (the curve, the choice, split share).
import sys, os, json, time, math, hashlib, collections
import numpy as np
HERE = os.path.dirname( os.path.abspath( __file__ ) )
from pool_data import load_lang, load_py, LANGS
from pool_eval import place, metrics
import pool_feats, pool_fit

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
OUT = ARGS[0]
NT, DEPTH, MINLEAF, LR = int( OPT.get( "trees", 300 ) ), int( OPT.get( "depth", 3 ) ), int( OPT.get( "minleaf", 50 ) ), float( OPT.get( "lr", 0.1 ) )
EVERY = int( OPT.get( "every", 25 ) ); PYW = float( OPT.get( "pyw", 1.0 ) ); LANGW = OPT.get( "langw", "equal" )
EXTRA = pool_feats.expand( OPT.get( "extra", "" ) )
USE = OPT.get( "family", OPT.get( "langs", ",".join( ( "python", ) + LANGS ) ) ).split( "," )
FRAC, SEED, FF = float( OPT.get( "frac", 1.0 ) ), OPT.get( "seed", "0" ), float( OPT.get( "ff", 1.0 ) )
DUMP_AT = [ int( v ) for v in OPT.get( "dump-at", "" ).split( "," ) if v ]
PATIENCE = int( OPT.get( "patience", 0 ) )
if EVERY < 1 or NT < EVERY: sys.exit( f"train_pool.py: --trees={NT} is under --every={EVERY}: no dev-A checkpoint would run, so no tree count could be chosen" )
T0 = time.time()

REDUMP = OPT.get( "redump" )   # OUT:CFG — read bench/ltr/pooled/redump.py's output for config CFG instead of the mining dumps
if REDUMP:
    sys.path.insert( 0, os.path.join( HERE, "..", "..", "ltr", "pooled" ) )
    import redump_data

def load( lang ):
    if REDUMP:
        out, cfg = REDUMP.rsplit( ":", 1 ); return ( redump_data.load( lang, cfg, out ), ) * 2
    return ( load_py( "tune" ), load_py( "dev" ) ) if lang == "python" else ( load_lang( lang, OPT.get( "q", "qfull" ) ), ) * 2

# A training query's answer rows are never read: the fit takes its matrix and labels. Dropped as each language loads, they are most of a
# re-dump's memory (Loc-Bench keeps every ext row as base). The trees are the same either way.
UNUSED_IN_FIT = ( "base", "base_names", "C", "gfn", "gfile" )
# Each instance's matrix (the 22 + the extra columns) is built as its language loads; the inputs only the columns read (spans, task, kind,
# and for a training query its X and key) are dropped then. The spans alone are 2.85M entries for Python. place() still reads a dev-A
# instance's X and key.
def premat( i, train ):
    i["_M"] = pool_fit.mat( i, EXTRA )
    for k in ( "spans", "task", "kind", "_fc" ) + ( ( "X", "key" ) if train else () ): i.pop( k, None )
names, train, dev = None, [], []
for lang in USE:
    tr, dv = load( lang )
    dup = [ c for c in EXTRA if c in tr["names"] ]
    if dup: sys.exit( f"train_pool.py: --extra {dup} is already a column of {lang}'s dump (the binary dumps it): drop it from --extra" )
    nm = tr["names"] + EXTRA
    if names is None: names = nm
    assert nm == names
    repos = sorted( { i["repo"] for i in tr["inst"] if i["split"] == "tune" },
                    key=lambda r: hashlib.sha256( f"pool-frac\0{SEED}\0{lang}/{r}".encode() ).hexdigest() )
    keep = set( repos[: math.ceil( FRAC * len( repos ) )] )
    for i in tr["inst"]:
        if i["split"] == "tune" and i["repo"] in keep and i["X"] is not None and i["y"].sum() > 0:
            for k in UNUSED_IN_FIT: i.pop( k, None )
            premat( i, True ); train.append( i )
    for i in dv["inst"]:
        if i["split"] == "devA":
            if i["X"] is not None: premat( i, False )
            dev.append( i )
    del tr, dv
    pool_feats.clear_side()
PI = names.index( "place" )
def mat( i ): return pool_fit.mat( i, EXTRA )
nq = collections.Counter( i["lang"] for i in train )
print( f"# train {len( train )} queries {dict( nq )}, {len( names )} features; dev-A {len( dev )}; "
       f"query weights {LANGW} pyw={PYW}", flush=True )

# dev-A: baseline (stage 2 off) metrics per instance, and the matrices
devX = [ mat( i ) if i["X"] is not None else None for i in dev ]
off = [ metrics( i, i["base"] ) for i in dev ]
def score_dev( S ):
    """S: list of score arrays (or None) per dev instance -> {lang: {metric: delta pp vs off}} and the macro objective"""
    acc = collections.defaultdict( lambda: collections.defaultdict( list ) )
    for i, s, o in zip( dev, S, off ):
        m = metrics( i, place( i, s, PI ) )
        for k, v in m.items():
            if v is not None: acc[i["lang"]][k].append( float( v ) - float( o[k] ) )
    per = { l: { k: 100.0 * np.mean( v ) for k, v in d.items() } for l, d in acc.items() }
    obj = float( np.mean( [ ( per[l]["fn@5"] + per[l]["fn@10"] ) / 2 for l in per ] ) )
    return per, obj

pool_fit.release_caches( dev )   # the dev-A columns are in devX now; place() still reads each instance's own X
for i in dev: i.pop( "spans", None ); i.pop( "task", None )   # read only by the columns devX already holds
devS = [ np.zeros( len( x ) ) if x is not None else None for x in devX ]
curve = []
def on_tree( t, tree ):
    for k, x in enumerate( devX ):
        if x is not None: devS[k] = devS[k] + tree.predict( x )
    if ( t + 1 ) % EVERY == 0:
        per, obj = score_dev( devS )
        curve.append( dict( trees=t + 1, obj=obj, per=per ) )
        print( f"# {t + 1:4d} trees  obj {obj:+.3f}  " + " ".join( f"{l} {per[l]['fn@10']:+.1f}/{per[l]['fn@5']:+.1f}/{per[l]['fn@1']:+.1f}"
                                                              for l in sorted( per ) ) + f"  ({time.time() - T0:.0f}s)", flush=True )
        lead = max( curve, key=lambda c: ( round( c["obj"], 6 ), -c["trees"] ) )["trees"]
        if PATIENCE and t + 1 - lead >= PATIENCE:
            print( f"# stopped at {t + 1} trees: no dev-A gain since {lead} (patience {PATIENCE})", flush=True )
            return True
    return False
m, _ = pool_fit.fit( train, EXTRA, NT, pool_fit.FitCfg( depth=DEPTH, lr=LR, minleaf=MINLEAF, langw=LANGW, pyw=PYW, ff=FF ), on_tree )
full = list( m.trees )
for n in DUMP_AT:
    if n > len( full ): continue
    m.trees = full[:n]; pool_fit.write_table( m, len( names ), os.path.splitext( OUT )[0] + f"_t{n}.txt" )
m.trees = full
best = max( curve, key=lambda c: ( round( c["obj"], 6 ), -c["trees"] ) )
m.trees = m.trees[: best["trees"]]

pool_fit.write_table( m, len( names ), OUT )
# importance: split count and total gain proxy (sum over splits of |leaf spread| is not kept by lambdamart.py, so count splits)
splits = collections.Counter( names[f] for tr in m.trees for f in tr.feature )
json.dump( dict( opts=dict( trees=NT, depth=DEPTH, minleaf=MINLEAF, lr=LR, pyw=PYW, langw=LANGW, extra=EXTRA, langs=USE, frac=FRAC, seed=SEED, ff=FF, patience=PATIENCE, fitted=len( full ),
                           every=EVERY, q=OPT.get( "q", "qfull" ),
                           # the re-dump's config and its OUT directory's name only (a full path would carry a local home directory)
                           redump=( os.path.basename( os.path.normpath( REDUMP.rsplit( ":", 1 )[0] ) ) + ":" + REDUMP.rsplit( ":", 1 )[1] ) if REDUMP else None ), names=names,
                 chosen=best["trees"], best=best, curve=curve, splits=dict( splits.most_common() ), train_queries=dict( nq ) ),
           open( os.path.splitext( OUT )[0] + ".json", "w" ), indent=1 )
print( f"# chosen {best['trees']} trees (obj {best['obj']:+.3f}); splits: " + ", ".join( f"{n} {c}" for n, c in splits.most_common( 12 ) )
       + f"; done in {time.time() - T0:.0f}s" )
