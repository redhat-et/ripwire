#!/usr/bin/env python3
# redump_lock.py — the lock of the stage-2 table refit on the combined re-dump (bench/learned/TRAINING.md, "Combined re-dump"): the sha256
# of the run binary and its first-pass and null tables, and per re-dump set, of its pair records, each config's block feature files and
# the source rows the gold comes from (lock.py's digest rule), plus the fit's options, the choice and the table's sha256.
#   redump_lock.py lock OUT BIN_DIR TABLE.txt TRAIN.json LOCK.json CFG [--decision=TEXT] [--side=DIR]   write the lock
#   redump_lock.py inputs OUT BIN_DIR [--side=DIR]                                                        print every input digest (pipeline.py compares)
# --side: the fit read title_cover (column 31) from ifm_title.py's side files in DIR; the lock adds their sha256 (TITLE_LOCK.json).
# OUT: redump.py's --out; BIN_DIR: the run's ripwire, r50.txt, r100.txt, null.txt. The Loc-Bench spans are read from the frozen clone pool
# at each pair's base commit (git cat-file), which the lock names but does not hash.
import os, sys, json, glob
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
import lock as PL
import redump_data as RDD

CFGS = tuple( RDD.HEAD_OF )
BIN_FILES = ( "ripwire", "r50.txt", "r100.txt", "null.txt" )
SIDE_FILES = ( "title_cover_side_tune.tsv.gz", "title_cover_side_devA.tsv.gz" )

def sets_of( out ):
    return [ s for l in sorted( RDD.LANG_SETS ) for s in RDD.LANG_SETS[l] if glob.glob( os.path.join( out, s, "*.json.gz" ) ) ]

def inputs( out, bindir, side=None ):
    res = { "binary": { f: PL.sha( os.path.join( bindir, f ) ) for f in BIN_FILES }, "sets": {} }
    if side:
        res["side"] = { f: PL.sha( os.path.join( side, f ) ) for f in SIDE_FILES }
    for s in sets_of( out ):
        e = { "pairs": PL.digest( glob.glob( os.path.join( out, s, "*.json.gz" ) ) ), "rows": PL.sha( RDD.rows_path( s ) ) }
        for c in CFGS: e["feat_" + c] = PL.digest( glob.glob( os.path.join( out, s, "feat", c, "*.tsv.gz" ) ) )
        if not ( s.startswith( "lb_" ) or s.startswith( "py2_" ) or "_r2_" in s ):   # redump_data.split_of: a mined set's split membership
            for sp in ( "tune", "devA" ): e[f"split_{sp}"] = PL.sha( os.path.join( RDD.source_dir( s ), f"{sp}_ids.txt" ) )
        res["sets"][s] = e
    return res

def flat( d, pre="" ):
    for k in sorted( d ):
        v = d[k]
        if isinstance( v, dict ) and "digest" not in v: yield from flat( v, pre + k + "." )
        else: yield pre + k, ( f"{v['files']} files {v['digest']}" if isinstance( v, dict ) else v )

def main():
    cmd = sys.argv[1]
    args = [ a for a in sys.argv[2:] if not a.startswith( "--" ) ]
    opt = dict( a[2:].split( "=", 1 ) for a in sys.argv[2:] if a.startswith( "--" ) and "=" in a )
    if cmd == "inputs":
        for k, v in flat( inputs( args[0], args[1], opt.get( "side" ) ) ): print( k, v )
        return
    out, bindir, table, trainj, lockf, cfg = args
    T = json.load( open( trainj ) )
    lk = dict( digest_rule="sha256 over the files in sorted name order of: basename, a NUL byte, then the raw 32-byte sha256 of the file",
               config=cfg, head=RDD.HEAD_OF[cfg], features=T["names"], opts=T["opts"], chosen_trees=T["chosen"], train_queries=T["train_queries"],
               objective=T["best"]["obj"], table_sha256=PL.sha( table ), decision=opt.get( "decision", "" ),
               spans="Loc-Bench: python ast over the frozen clone pool at each base commit (LEARNED_FN073/devset/frozen/repos, RIPWIRE_LEARNED_DATA/repos); "
                     "mined: the source pair's LTR dump",
               inputs=inputs( out, bindir, opt.get( "side" ) ) )
    json.dump( lk, open( lockf, "w" ), indent=1 ); print( f"# wrote {lockf}: {len( lk['inputs']['sets'] )} sets, table {lk['table_sha256']}" )

if __name__ == "__main__":
    main()
