#!/usr/bin/env python3
# cv_pool.py — per-language estimates from more issues than one dev split holds, WITHOUT dev-B: 5 repo-grouped folds over every mined
# language's tune + dev-A instances (folds sha256("ripwire-ml-cv\0" + lang + "/" + repo) % 5) plus Python's tune; each fold is scored by
# tables trained on the other four (fixed tree count, no selection inside), and the shipped table is scored on the same instances.
#   cv_pool.py OUT.json VARIANT=extras[@trees] ...      e.g.  pool22=@125 nt=nest,twin@175
# Every variant is compared with the shipped table, and every variant after the first also with the first ("<name> vs <first>").
# Python's rows are in-sample for the shipped table (it was trained on Python tune), so Python is left out of the per-language rows.
import sys, os, json, hashlib, collections
import numpy as np
from pool_data import load_lang, load_py, LANGS
from pool_eval import load_trees, predict_table, place, metrics, paired, fmt
import pool_fit, pool_feats

HERE = os.path.dirname( os.path.abspath( __file__ ) )
OUT = sys.argv[1]
VARS = []
for a in sys.argv[2:]:
    name, spec = a.split( "=", 1 ); ex, _, nt = spec.partition( "@" )
    VARS.append( ( name, pool_feats.expand( ex ), int( nt or 175 ) ) )
K = 5
def fold_of( i ): return int( hashlib.sha256( ( "ripwire-ml-cv\0" + i["lang"] + "/" + i["repo"] ).encode() ).hexdigest(), 16 ) % K

inst = [ i for i in load_py( "tune" )["inst"] if i["X"] is not None ]
for lang in LANGS:
    inst += [ i for i in load_lang( lang )["inst"] if i["split"] in ( "tune", "devA" ) ]
PI = load_lang( "go" )["names"].index( "place" )
ref = load_trees( os.path.join( HERE, "..", "model.txt" ) )
key = lambda i: i["lang"] + ":" + i["iid"]
res = { "off": {}, "ref": {} }; repo = {}
for i in inst:
    if i["lang"] == "python": continue
    res["off"][key( i )] = metrics( i, i["base"] ); repo[key( i )] = i["lang"] + "/" + i["repo"]
    res["ref"][key( i )] = metrics( i, place( i, predict_table( ref, i["X"] ), PI ) ) if i["X"] is not None else res["off"][key( i )]
for name, ex, nt in VARS:
    res[name] = {}
    for k in range( K ):
        train = [ i for i in inst if fold_of( i ) != k and i["X"] is not None and i["y"].sum() > 0 ]
        m, nq = pool_fit.fit( train, ex, nt )
        for i in inst:
            if fold_of( i ) != k or i["lang"] == "python": continue
            res[name][key( i )] = metrics( i, place( i, m.predict( pool_fit.mat( i, ex ) ), PI ) ) if i["X"] is not None else res["off"][key( i )]
        print( f"# {name} fold {k}: {len( train )} training queries", flush=True )
    for i in inst: i.pop( "_fc", None )
print( "| set | metric | n | base | cand | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
out = {}
for l in LANGS + ( "9 langs", ):
    ids = [ k for k in res["off"] if l == "9 langs" or k.startswith( l + ":" ) ]
    print( fmt( f"{l} ref vs off", paired( res["off"], res["ref"], repo, ids ), ( "fn@1", "fn@5", "fn@10" ) ) )
    for name, _, _ in VARS:
        a = paired( res["ref"], res[name], repo, ids )
        print( fmt( f"{l} {name} vs ref", a, ( "fn@1", "fn@5", "fn@10" ) ) ); out[f"{l}|{name}"] = a
        if name != VARS[0][0]:
            b = paired( res[VARS[0][0]], res[name], repo, ids )
            print( fmt( f"{l} {name} vs {VARS[0][0]}", b, ( "fn@1", "fn@5", "fn@10" ) ) ); out[f"{l}|{name}|vs|{VARS[0][0]}"] = b
    sys.stdout.flush()
json.dump( out, open( OUT, "w" ), indent=0 )
