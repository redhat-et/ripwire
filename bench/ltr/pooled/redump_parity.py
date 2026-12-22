#!/usr/bin/env python3
# redump_parity.py — the offline stage-2 replay against the binary, on a redump.py --check=1 run: per pair and config, the shipped table
# (bench/stage2/model.txt, the 22 base columns) predicted on the dumped block and placed by pool_eval.place with the config's head must give
# the binary's own answer with that table on that block (check.<cfg>.s2_shipped), row for row over the first 200. Also prints the other
# --check verdicts. A config passes when every pair does: then a table fitted on these dumps is scored offline as the binary would run it.
#   redump_parity.py OUT [--langs=ruby,python,...]
import os, sys, json, gzip, glob, collections
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
import redump_data as RDD
from pool_eval import load_trees, predict_table, place

OUT = sys.argv[1]
OPT = dict( a[2:].split( "=", 1 ) for a in sys.argv[2:] if a.startswith( "--" ) and "=" in a )
T = load_trees( os.path.join( HERE, "..", "..", "stage2", "model.txt" ) )
present = { os.path.basename( os.path.dirname( f ) ) for f in glob.glob( os.path.join( OUT, "*", "*.json.gz" ) ) }
langs = OPT.get( "langs", ",".join( l for l, sets in RDD.LANG_SETS.items() if present & set( sets ) ) ).split( "," )
fail = 0
for cfg in RDD.HEAD_OF:
    tally = collections.Counter()
    for lang in langs:
        R = RDD.load( lang, cfg, OUT ); PI = R["names"].index( "place" ) if R["names"] else None
        for i in R["inst"]:
            e = json.load( gzip.open( os.path.join( OUT, i["set"], i["iid"].replace( "/", "__" ) + ".json.gz" ) ) )
            c = e.get( "check", {} ).get( cfg )
            if c is None: tally["no-check"] += 1; continue
            # (path, symbol id, line): the binary's id is the ext rows' canon (a base row's third field), so same-line symbols (Ruby x / x=)
            # that swap or repeat differ here; a block row placed from outside the base carries only its short name and differs too
            want = [ ( x[0], x[1], x[2] ) for x in c["s2_shipped"] ]
            sc = predict_table( T, i["X"][:, : T["F"]] ) if i["X"] is not None else None
            got = [ ( r[0], r[2], r[3] ) for r in place( i, sc, PI )[: len( want )] ]
            tally["parity" if got == want else "DIFF"] += 1
            tally["null=off" if c["null_is_off"] else "NULL!=OFF"] += 1
            tally["feat same" if c["feat_same"] else "FEAT DIFF"] += 1
            if got != want and tally["DIFF"] <= 3:
                k = next( n for n, ( a, b ) in enumerate( zip( got, want ) ) if a != b ) if any( a != b for a, b in zip( got, want ) ) else min( len( got ), len( want ) )
                print( f"  DIFF {cfg} {i['set']} {i['iid']}: first difference at row {k}: replay {got[k:k + 2]} binary {want[k:k + 2]}" )
    bad = sum( v for k, v in tally.items() if k.isupper() or k.startswith( "NULL" ) or k.startswith( "FEAT" ) )
    if tally["parity"] + tally["DIFF"] == 0:
        print( f"  {cfg}: no checked pair (a --check=1 re-dump is needed): nothing compared, so this config cannot pass" ); bad += 1
    fail += bad
    print( f"{cfg}: {dict( tally )}" )
print( "redump_parity: PASS" if fail == 0 else f"redump_parity: FAIL ({fail})" )
sys.exit( 1 if fail else 0 )
