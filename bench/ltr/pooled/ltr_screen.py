#!/usr/bin/env python3
# ltr_screen.py — score first-pass tables per language and split, offline, paired against a reference (and against the pass off).
#   ltr_screen.py SPLITS REF CAND [CAND2 ...] [--langs=c,cpp,...] [--json=out.json]
# SPLITS: comma list of tune / devA / devB. REF and each CAND: a model.json, or `off` (the pre-rerank order). Each table reranks its own
# R (its params). Prints, per language and pooled over the nine mined languages, CAND vs REF and CAND vs off with the paired
# repo-clustered bootstrap (B = 2000, seed 20261210), on every ltr_eval metric.
import os, sys, json
import ltr_data, ltr_eval
from ltr_eval import load_model, predict, rerank, metrics
from pool_eval import paired, fmt

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
SPLITS = ARGS[0].split( "," )
TABLES = ARGS[1:]
USE = OPT.get( "langs", ",".join( ltr_data.LANGS + ( "python", "py2" ) ) ).split( "," )   # py2: Python round 2 (its own dev-A)
MODELS = { t: ( None if t == "off" else load_model( t ) ) for t in TABLES }

def score( inst, M ):
    if M is None: return metrics( inst, rerank( inst, None, 0 ) )
    return metrics( inst, rerank( inst, predict( M, inst["X"] ), M["R"] ) )

res = { t: {} for t in TABLES + [ "off" ] }
repo, lang_of, split_of = {}, {}, {}
for lang in USE:
    for inst in ltr_data.load( lang )["inst"]:
        if inst["split"] not in SPLITS: continue
        k = lang + ":" + inst["iid"]
        repo[k] = lang + "/" + inst["repo"]; lang_of[k] = lang; split_of[k] = inst["split"]
        res["off"][k] = score( inst, None )
        for t in TABLES:
            res[t][k] = res["off"][k] if t == "off" else score( inst, MODELS[t] )
ref = TABLES[0]
name = lambda t: t if t == "off" else os.path.basename( os.path.dirname( t ) ) + "/" + os.path.basename( t )
print( "| set | metric | n | base | cand | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
out = {}
for s in SPLITS:
    groups = [ ( l, [ k for k in res["off"] if lang_of[k] == l and split_of[k] == s ] ) for l in USE ]
    groups.append( ( "9 langs", [ k for k in res["off"] if lang_of[k] in ltr_data.LANGS and split_of[k] == s ] ) )
    for l, ids in groups:
        if not ids: continue
        if ref != "off":
            print( fmt( f"{l} {s} {name( ref )} vs off", paired( res["off"], res[ref], repo, ids ), ltr_eval.METRICS ) )
        for t in TABLES[1:]:
            a = paired( res[ref], res[t], repo, ids ); b = paired( res["off"], res[t], repo, ids )
            print( fmt( f"{l} {s} {name( t )} vs {name( ref )}", a, ltr_eval.METRICS ) )
            if ref != "off": print( fmt( f"{l} {s} {name( t )} vs off", b, ltr_eval.METRICS ) )
            out[f"{l}|{s}|{t}"] = dict( vs_ref=a, vs_off=b )
        print( flush=True )
if "json" in OPT: json.dump( out, open( OPT["json"], "w" ) )
