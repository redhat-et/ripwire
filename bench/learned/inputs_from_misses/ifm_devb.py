#!/usr/bin/env python3
# ifm_devb.py — the one pre-registered Loc-Bench dev-B read of bench/learned/INPUTS_FROM_MISSES.md section 9.
#   ifm_devb.py freeze MODELDIR      fit the three stage-2 tables on all tune (the mined tune sets and Loc-Bench tune, as ifm_posthoc.py) and
#                                    write MODELDIR/{base22,title_cover,six}.pkl + MANIFEST.json (sha256 of each, n); refuses to overwrite
#   ifm_devb.py check MODELDIR       replay the frozen tables on Loc-Bench dev-A: must reproduce ifm_posthoc.py's dev-A rows
#   ifm_devb.py read MODELDIR OUT.json   THE dev-B read. Needs IFM_DEVB_READ=1 and the frozen MANIFEST; run once.
# Reads the caches of ifm_screen.py ($IFM_WORK/cache) and ifm_lbtune.py ($IFM_WORK/lbtune/cache); the dev-B re-dump via IFM_REDUMP_DEVB.
import os, sys, json, pickle, hashlib
import ifm_screen as SC, ifm_data as D
sys.path.insert( 0, os.path.join( SC.HERE, "..", "..", "stage2", "pooled" ) )
sys.path.insert( 0, os.path.join( SC.HERE, "..", "..", "ltr" ) )      # the pickled tables are lambdamart objects
W = SC.WORK
ARMS = { "base22": (), "title_cover": ( "title_cover", ), "six": tuple( SC.S.SIGS ) }
ld = lambda f: pickle.load( open( f, "rb" ) )
sha = lambda f: hashlib.sha256( open( f, "rb" ).read() ).hexdigest()

def tune():
    I = [ i for s in SC.TUNE if s != "lb_tune" for i in ld( os.path.join( W, "cache", f"tune_{s}.pkl" ) ) ] + ld( os.path.join( W, "lbtune", "cache", "tune_lb_tune.pkl" ) )
    return [ i for i in I if i["X"] is not None ]

def frozen( md ):
    M = json.load( open( os.path.join( md, "MANIFEST.json" ) ) )
    for a in ARMS: assert sha( os.path.join( md, a + ".pkl" ) ) == M["sha256"][a], f"{a}.pkl differs from its MANIFEST"
    return { a: ld( os.path.join( md, a + ".pkl" ) ) for a in ARMS }

def replay( I, T, label ):
    hit = { a: { i["iid"]: float( SC.s2_fn10( i, T[a], ARMS[a] ) ) for i in I } for a in ARMS }
    shipped = { i["iid"]: float( SC.fn10( i, i["final"] ) ) for i in I }
    print( f"# {label}: {len( I )} instances\n| arm | group | n | against fn@10 | arm fn@10 | delta | CI | won/lost |\n|---|---|---|---|---|---|---|---|" )
    pair = lambda b, c: { "all": [ ( i["repo"], b[i["iid"]], c[i["iid"]] ) for i in I ] }
    return { "P1 six vs base22": SC.report( "P1: six vs base22", pair( hit["base22"], hit["six"] ) ),
             "P2 title_cover vs base22": SC.report( "P2: title_cover vs base22", pair( hit["base22"], hit["title_cover"] ) ),
             "six vs shipped": SC.report( "six vs the shipped table (descriptive)", pair( shipped, hit["six"] ) ),
             "title_cover vs shipped": SC.report( "title_cover vs the shipped table (descriptive)", pair( shipped, hit["title_cover"] ) ),
             "base22 vs shipped": SC.report( "base22 vs the shipped table (descriptive)", pair( shipped, hit["base22"] ) ) }

if __name__ == "__main__":
    cmd, md = sys.argv[1], sys.argv[2]
    if cmd == "freeze":
        os.makedirs( md, exist_ok=False ); I = tune(); M = dict( n_tune=len( I ), arms={ a: list( c ) for a, c in ARMS.items() }, sha256={} )
        for a, c in ARMS.items():
            f = os.path.join( md, a + ".pkl" ); pickle.dump( SC.fit_arm( I, c ), open( f, "wb" ) ); M["sha256"][a] = sha( f )
            print( f"# fitted {a} on {len( I )} tune instances: {M['sha256'][a][:16]}", flush=True )
        json.dump( M, open( os.path.join( md, "MANIFEST.json" ), "w" ), indent=1 )
    elif cmd == "check":
        I = [ i for i in ld( os.path.join( W, "cache", "devA_lb_devA.pkl" ) ) if i["ngold"] ]
        replay( I, frozen( md ), "Loc-Bench dev-A (check against ifm_posthoc.py)" )
    elif cmd == "read":
        assert os.environ.get( "IFM_DEVB_READ" ) == "1", "the dev-B read needs IFM_DEVB_READ=1"
        T = frozen( md ); D.EXT_CUT = 3000
        I = [ SC.compact( i ) for i in D.load( [ "lb_devB" ], "devB", out=os.environ["IFM_REDUMP_DEVB"] ) ]
        if len( I ) < 1400:   # INPUTS_FROM_MISSES.md section 9: the read runs on at least 1,400 successful dumps; below that it is "not run"
            json.dump( dict( n=len( I ), res="not run: fewer than 1,400 successful dev-B dumps" ), open( sys.argv[3], "w" ), indent=1 )
            sys.exit( f"dev-B read NOT RUN: {len( I )} successful dumps < 1,400 (the registered threshold)" )
        I = [ i for i in I if i["ngold"] ]
        json.dump( dict( n=len( I ), res=replay( I, T, "Loc-Bench dev-B, the pre-registered read" ) ), open( sys.argv[3], "w" ), indent=1 )
