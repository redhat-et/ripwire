#!/usr/bin/env python3
# ltr_train.py — the first-pass LTR table trained on POOLED tune splits (Python's research tune set + the nine mined languages' tune
# splits), selected on dev-A only: the dev-A curve is read every --every trees and the table is cut at the best macro objective, the mean
# over the nine mined languages of (fn@10 + block) / 2 (gain over the pass off, each language weighted equally). Python has no full-pool
# dev dump, so it trains but does not choose (ltr_cv.py measures it by repository folds).
#   ltr_train.py OUT.json [--R=50] [--langs=python,c,...] [--trees=600] [--depth=3] [--minleaf=50] [--lr=0.03] [--every=25]
#                 [--patience=0] [--pyw=1.0] [--langw=equal|rows]
# The learner is bench/ltr's (train_final.py's settings by default: gains 0/1/3 on the graded labels, truncation 30, the residual start
# rank_log x -2) through pool_fit.fit. Training rows: a task of 200+ bytes, ranked rows (gen & 1) with rank <= R — train_final.py's set.
# --R: the head the table is trained on and reranks (ltrmodel's kLtrRerankRows). --langw=equal scales every language's queries to the
# same total weight (Python then x pyw). --patience: stop once dev-A has not improved for that many trees (0 = fit all --trees).
# Writes OUT.json (train_final.py's model.json schema: gen_header.py compiles it) and OUT.curve.json (the dev-A curve and the choice).
import sys, os, json, time, collections
import numpy as np
import ltr_data
from ltr_eval import rerank, metrics, MIN_CHARS
import pool_fit

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
OUT = ARGS[0]
R = int( OPT.get( "R", 50 ) )
NT, DEPTH, MINLEAF, LR = int( OPT.get( "trees", 600 ) ), int( OPT.get( "depth", 3 ) ), int( OPT.get( "minleaf", 50 ) ), float( OPT.get( "lr", 0.03 ) )
EVERY, PATIENCE = int( OPT.get( "every", 25 ) ), int( OPT.get( "patience", 0 ) )
if EVERY < 1 or NT < EVERY: sys.exit( f"ltr_train.py: --trees={NT} is under --every={EVERY}: no dev-A checkpoint would run, so no tree count could be chosen" )
PYW, LANGW = float( OPT.get( "pyw", 1.0 ) ), OPT.get( "langw", "equal" )
USE = OPT.get( "langs", ",".join( ( "python", ) + ltr_data.LANGS ) ).split( "," )
T0 = time.time()

names, train, dev = None, [], []
for lang in USE:
    D = ltr_data.load( lang )
    names = names or D["names"]
    assert D["names"] == names
    for i in D["inst"]:
        if i["split"] == "tune" and i["chars"] >= MIN_CHARS:
            keep = i["train"] & ( i["rank"] <= R )
            if keep.any() and i["y"][keep].max() > 0: train.append( dict( X=i["X"][keep], y=i["y"][keep], lang=i["lang"] ) )   # py2 is python
        elif i["split"] == "devA": dev.append( i )
INIT = names.index( "rank_log" )
nq = collections.Counter( i["lang"] for i in train )
print( f"# R={R}: train {len( train )} queries {dict( nq )}, {sum( len( i['y'] ) for i in train )} rows; dev-A {len( dev )}; "
       f"query weights {LANGW} pyw={PYW}", flush=True )

off = [ metrics( i, rerank( i, None, R ) ) for i in dev ]
def score_dev( S ):
    acc = collections.defaultdict( lambda: collections.defaultdict( list ) )
    for i, s, o in zip( dev, S, off ):
        m = metrics( i, rerank( i, s, R ) )
        for k, v in m.items():
            if v is not None: acc[i["lang"]][k].append( float( v ) - float( o[k] ) )
    per = { l: { k: 100.0 * np.mean( v ) for k, v in d.items() } for l, d in acc.items() }
    obj = float( np.mean( [ ( per[l]["fn@10"] + per[l]["block"] ) / 2 for l in per if l != "python" ] ) )
    return per, obj

devS = [ -2.0 * i["X"][:, INIT].astype( np.float64 ) for i in dev ]
curve = []
def on_tree( t, tree ):
    for k, i in enumerate( dev ): devS[k] = devS[k] + tree.predict( i["X"] )
    if ( t + 1 ) % EVERY == 0:
        per, obj = score_dev( devS )
        curve.append( dict( trees=t + 1, obj=obj, per=per ) )
        print( f"# {t + 1:4d} trees  obj {obj:+.3f}  " + " ".join( f"{l} {per[l]['fn@10']:+.1f}/{per[l]['block']:+.1f}/{per[l]['complete@100']:+.1f}"
                                                              for l in sorted( per ) ) + f"  ({time.time() - T0:.0f}s)", flush=True )
        lead = max( curve, key=lambda c: ( round( c["obj"], 6 ), -c["trees"] ) )["trees"]
        if PATIENCE and t + 1 - lead >= PATIENCE:
            print( f"# stopped at {t + 1} trees: no dev-A gain since {lead} (patience {PATIENCE})", flush=True )
            return True
    return False

cfg = pool_fit.FitCfg( depth=DEPTH, lr=LR, minleaf=MINLEAF, langw=LANGW, pyw=PYW, gains=( 0.0, 1.0, 3.0 ), trunc=30, init_feature=INIT, init_weight=-2.0 )
m, _ = pool_fit.fit( train, [], NT, cfg, on_tree )
best = max( curve, key=lambda c: ( round( c["obj"], 6 ), -c["trees"] ) )
trees = m.trees[: best["trees"]]
params = dict( R=R, trees=best["trees"], depth=DEPTH, lr=LR, min_leaf=MINLEAF, l2=float( m.l2 ), trunc=30, gains="0,1,3", init="rank_log:-2",
               min_chars=MIN_CHARS, init_feature=INIT, init_weight=-2.0, langs=USE, pyw=PYW, langw=LANGW, fitted=len( m.trees ), every=EVERY,
               patience=PATIENCE )
json.dump( dict( feature_names=names, params=params,
                 trees=[ dict( feature=t.feature, threshold=t.threshold, left=t.left, right=t.right, leaf=t.leaf ) for t in trees ],
                 data_sha256="bench/stage2/pooled/DATA_LOCK.json (the pooled LTR inputs)", n_queries=len( train ),
                 n_rows=int( sum( len( i["y"] ) for i in train ) ),
                 train_note=f"pooled first pass: tune splits of {','.join( USE )} (Python: the research tune set), R={R}, cut on dev-A" ),
           open( OUT, "w" ) )
splits = collections.Counter( names[f] for tr in trees for f in tr.feature )
json.dump( dict( opts=params, chosen=best["trees"], best=best, curve=curve, splits=dict( splits.most_common() ), train_queries=dict( nq ) ),
           open( os.path.splitext( OUT )[0] + ".curve.json", "w" ), indent=1 )
print( f"# chosen {best['trees']} trees (obj {best['obj']:+.3f}); splits: " + ", ".join( f"{n} {c}" for n, c in splits.most_common( 12 ) )
       + f"; done in {time.time() - T0:.0f}s", flush=True )
