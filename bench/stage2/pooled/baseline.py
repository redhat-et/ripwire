#!/usr/bin/env python3
# baseline.py — step 1: the shipped table (bench/stage2/model.txt) vs stage 2 off, per language and split, offline; and, for the mined
# languages, the replay's agreement with the binary's own stage-2-ON answer (run C of the dump) on every metric.
#   baseline.py [model.txt] [splits=devB] > baseline.md
import sys, os
from pool_data import load_lang, load_py, LANGS
from pool_eval import load_trees, predict_table, place, metrics, paired, fmt, METRICS

HERE = os.path.dirname( os.path.abspath( __file__ ) )
MODEL = sys.argv[1] if len( sys.argv ) > 1 else os.path.join( HERE, "..", "model.txt" )
SPLITS = ( sys.argv[2] if len( sys.argv ) > 2 else "devB" ).split( "," )
T = load_trees( MODEL )
print( f"model {MODEL}\n\n| set | metric | n | off | table | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
pooled_B, pooled_C, pooled_repo, pooled_ids = {}, {}, {}, {}
for lang in LANGS + ( "python", ):
    R = load_py( "dev" ) if lang == "python" else load_lang( lang )
    PI = R["names"].index( "place" )
    B, C, agree, repo = {}, {}, [], {}
    for inst in R["inst"]:
        sc = predict_table( T, inst["X"] ) if inst["X"] is not None else None
        rows = place( inst, sc, PI )
        B[inst["iid"]] = metrics( inst, inst["base"] ); C[inst["iid"]] = metrics( inst, rows ); repo[inst["iid"]] = lang + "/" + inst["repo"]
        if inst.get( "C" ):
            agree.append( all( metrics( inst, inst["C"] )[m] == C[inst["iid"]][m] for m in METRICS ) )
    for s in ( SPLITS if lang != "python" else [ "devA" ] ):
        ids = [ i["iid"] for i in R["inst"] if i["split"] == s ]
        print( fmt( f"{lang} {s}", paired( B, C, repo, ids ) ) )
        pooled_ids.setdefault( s, [] ).extend( ids ) if lang != "python" else None
    pooled_B.update( B ); pooled_C.update( C ); pooled_repo.update( repo )
    if agree: print( f"<!-- {lang}: replay vs binary run C agree on every metric for {sum( agree )} / {len( agree )} -->", flush=True )
for s, ids in pooled_ids.items():
    print( fmt( f"9 langs {s}", paired( pooled_B, pooled_C, pooled_repo, ids ) ) )
