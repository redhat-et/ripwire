#!/usr/bin/env python3
# ltr_cv.py — Python's measure for the pooled first pass. Python has no full-pool dev dump, so its research tune set is split into five
# repository folds (sha256("ripwire-ml-cv\0python/" + repo) % 5, cv_pool.py's rule); each fold is scored by tables fit WITHOUT its
# repositories: the shipped recipe on Python alone, and each pooled variant (Python's other folds + every mined language's tune split).
# The shipped table itself saw all of this set, so it is no reference here; the Python-only refit is.
#   ltr_cv.py OUT.json NAME=R:LANGS:TREES ...      (LANGS: python | pooled | pooled+py2 (Python round 2's tune split added to every
#                                                   fold's training; its repos are disjoint from these); TREES: that variant's dev-A choice)
#   e.g. ltr_cv.py cv.json py=50:python:300 pooled50=50:pooled:350 pooled200=200:pooled:250
# Prints each variant vs the pass off, and every variant after the first vs the first, on Python's held-out folds (paired repo-clustered
# bootstrap, B = 2000, seed 20261210), then ltr_moves.py's table of each later variant against the first.
import sys, json, hashlib
import ltr_data, ltr_eval
from ltr_eval import rerank, metrics, MIN_CHARS
from pool_eval import paired, fmt
import pool_fit, collections
import ltr_moves

OUT = sys.argv[1]
VARS = []
for a in sys.argv[2:]:
    n, spec = a.split( "=", 1 ); R, langs, nt = spec.split( ":" )
    VARS.append( ( n, int( R ), langs, int( nt ) ) )
K = 5
fold_of = lambda repo: int( hashlib.sha256( f"ripwire-ml-cv\0python/{repo}".encode() ).hexdigest(), 16 ) % K
PYI = ltr_data.load( "python" )["inst"]
NAMES = ltr_data.load( "python" )["names"]
WANT = { v[2] for v in VARS }                # load an extra set only when a requested variant trains on it
MINED = [ i for l in ltr_data.LANGS for i in ltr_data.load( l )["inst"] if i["split"] == "tune" ] if WANT - { "python" } else []
PY2 = [ i for i in ltr_data.load( "py2" )["inst"] if i["split"] == "tune" ] if "pooled+py2" in WANT else []
EXTRA = { "python": [], "pooled": MINED, "pooled+py2": MINED + PY2 }
INIT = NAMES.index( "rank_log" )

def rows( i, R ):
    if i["chars"] < MIN_CHARS: return None
    keep = i["train"] & ( i["rank"] <= R )
    return dict( X=i["X"][keep], y=i["y"][keep], lang=i["lang"] ) if keep.any() and i["y"][keep].max() > 0 else None

res = { "off": {}, **{ v[0]: {} for v in VARS } }
orders = { v[0]: {} for v in VARS }          # held-out orders, for the moves of each variant against the first
repo = { i["iid"]: i["repo"] for i in PYI }
for i in PYI: res["off"][i["iid"]] = metrics( i, rerank( i, None, 0 ) )
for name, R, langs, nt in VARS:
    for k in range( K ):
        pool = [ i for i in PYI if fold_of( i["repo"] ) != k ] + EXTRA[langs]
        train = [ r for r in ( rows( i, R ) for i in pool ) if r is not None ]
        cfg = pool_fit.FitCfg( depth=3, lr=0.03, minleaf=50, gains=( 0.0, 1.0, 3.0 ), trunc=30, init_feature=INIT, init_weight=-2.0 )
        m, _ = pool_fit.fit( train, [], nt, cfg )
        for i in PYI:
            if fold_of( i["repo"] ) == k:
                orders[name][i["iid"]] = rerank( i, m.predict( i["X"] ), R )
                res[name][i["iid"]] = metrics( i, orders[name][i["iid"]] )
        print( f"# {name} fold {k}: {len( train )} training queries", flush=True )
ids = sorted( res["off"] )
print( "| set | metric | n | base | cand | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
out = {}
for n, *_ in VARS:
    out[f"{n} vs off"] = paired( res["off"], res[n], repo, ids ); print( fmt( f"python CV {n} vs off", out[f"{n} vs off"], ltr_eval.METRICS ) )
for n, *_ in VARS[1:]:
    out[f"{n} vs {VARS[0][0]}"] = paired( res[VARS[0][0]], res[n], repo, ids )
    print( fmt( f"python CV {n} vs {VARS[0][0]}", out[f"{n} vs {VARS[0][0]}"], ltr_eval.METRICS ) )
RA = VARS[0][1]
for n, R, *_ in VARS[1:]:
    c = collections.Counter()
    for i in PYI: ltr_moves.count( c, i, orders[VARS[0][0]][i["iid"]], orders[n][i["iid"]], RA )
    print( f"\nmoves, {n} against {VARS[0][0]} (held-out folds)\n" + ltr_moves.header( RA, R ) + "\n" + ltr_moves.row( "python", c, RA, R ) )
json.dump( out, open( OUT, "w" ) )
