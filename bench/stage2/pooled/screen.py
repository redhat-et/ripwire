#!/usr/bin/env python3
# screen.py — score stage-2 tables per language and split, offline, paired against each other and against stage 2 off.
#   screen.py SPLITS REF.txt[:extras] CAND.txt[:extras] [CAND2...] [--langs=...] [--json=out.json] [--redump=OUT:CFG] [--inst=out.json]
# --inst: also write every instance's metrics (off and each table), its language, split and repo, for xconfig.py's cross-config pairing.
# --redump: score on bench/ltr/pooled/redump.py's output for config CFG (redump_data.py) instead of the mining dumps.
# SPLITS: comma list of devA / devB / tune (Python reads its own dev-A / dev-B lists); a table's :extras is pool_feats.expand's spec
# (the columns it was trained with, after the 22). Prints, per language and pooled over the nine mined languages: CAND vs REF and CAND
# vs off, LocAgent-exact, with the paired repo-clustered bootstrap.
import sys, json, collections
import numpy as np
from pool_data import load_lang, load_py, LANGS
from pool_eval import load_trees, predict_table, place, metrics, paired, fmt
import pool_feats

ARGS = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) and "=" in a )
SPLITS = ARGS[0].split( "," )
TABLES = []
for a in ARGS[1:]:
    p, _, ex = a.partition( ":" )
    if any( t[0] == p for t in TABLES ):   # results are keyed by the table path: the same table under two extras specs would share one entry
        sys.exit( f"screen.py: {p} is given twice; results are keyed by path, so copy the table to a second path to compare two extras specs" )
    TABLES.append( ( p, load_trees( p ), pool_feats.expand( ex ) ) )
USE = OPT.get( "langs", ",".join( LANGS + ( "python", ) ) ).split( "," )
res = { t[0]: {} for t in TABLES }; off = {}; repo = {}; split_of = {}; lang_of = {}
if OPT.get( "redump" ):   # OUT:CFG — read bench/ltr/pooled/redump.py's output for config CFG instead of the mining dumps
    import os
    sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "ltr", "pooled" ) )
    import redump_data
for lang in USE:
    if OPT.get( "redump" ): R = redump_data.load( lang, OPT["redump"].rsplit( ":", 1 )[1], OPT["redump"].rsplit( ":", 1 )[0] )
    elif lang == "python":   # Python's research tune set and its dev set (devA / devB) are separate loads: read each one a split asks for
        parts = [ load_py( w ) for w in ( [ "dev" ] if set( SPLITS ) - { "tune" } else [] ) + ( [ "tune" ] if "tune" in SPLITS else [] ) ]
        R = dict( names=parts[0]["names"], inst=[ i for P in parts for i in P["inst"] ] )
    else: R = load_lang( lang )
    PI = R["names"].index( "place" )
    for inst in R["inst"]:
        if inst["split"] not in SPLITS: continue
        iid = lang + ":" + inst["iid"]
        off[iid] = metrics( inst, inst["base"] ); repo[iid] = lang + "/" + inst["repo"]; split_of[iid] = inst["split"]; lang_of[iid] = lang
        for p, T, ex in TABLES:
            if inst["X"] is None: res[p][iid] = off[iid]; continue
            X = inst["X"] if not ex else np.concatenate( [ inst["X"], pool_feats.columns( inst, ex ) ], axis=1 ).astype( np.float32 )
            # a table reads the first F columns: the dump's (22 for the older dumps; the re-dump's binary writes 30, the pooled 8 included)
            # then its extras. With extras they must follow the dump's columns exactly; without, the table may read a prefix (the shipped 22).
            assert ( T["F"] == X.shape[1] ) if ex else ( T["F"] <= X.shape[1] ), ( p, T["F"], X.shape[1], ex )
            res[p][iid] = metrics( inst, place( inst, predict_table( T, X ), PI ) )
        inst.pop( "_fc", None )
ref = TABLES[0][0]
print( "| set | metric | n | base | cand | delta | 95% CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
out = {}
for s in SPLITS:
    groups = [ ( l, [ i for i in off if lang_of[i] == l and split_of[i] == s ] ) for l in USE ]
    groups.append( ( "9 langs", [ i for i in off if lang_of[i] != "python" and split_of[i] == s ] ) )
    for l, ids in groups:
        if not ids: continue
        for p, _, _ in TABLES[1:]:
            a = paired( res[ref], res[p], repo, ids ); b = paired( off, res[p], repo, ids )
            print( fmt( f"{l} {s} {p.rsplit( '/', 1 )[-1]} vs ref", a ) ); print( fmt( f"{l} {s} {p.rsplit( '/', 1 )[-1]} vs off", b ) )
            out[f"{l}|{s}|{p}"] = dict( vs_ref=a, vs_off=b )
        if len( TABLES ) == 1 or OPT.get( "refoff" ):
            print( fmt( f"{l} {s} ref vs off", paired( off, res[ref], repo, ids ) ) )
if OPT.get( "json" ): json.dump( out, open( OPT["json"], "w" ), indent=0 )
if OPT.get( "inst" ):
    json.dump( dict( redump=OPT.get( "redump" ), tables=[ t[0] for t in TABLES ],
                     inst={ i: dict( lang=lang_of[i], split=split_of[i], repo=repo[i], off=off[i], **{ t[0]: res[t[0]][i] for t in TABLES } ) for i in off } ),
               open( OPT["inst"], "w" ) )
