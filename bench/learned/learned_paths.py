#!/usr/bin/env python3
# learned_paths.py — every data location the bench/learned scripts read or write. Nothing here is machine-specific: one root,
# RIPWIRE_LEARNED_DATA (default ./learned-data, resolved against the working directory), and one variable per location that
# overrides the root. The research copies these scripts came from hard-coded one machine's paths; each such path is now a call here
# with the same layout underneath, so a run with these variables set to the old locations behaves exactly as the original did.
#
#   <root>/locbench/datasets/rows_czlll__Loc-Bench_V1_test_560.json   Loc-Bench V1 test rows (EVAL_FROZEN for Loc-Bench runs)
#   <root>/locbench/repos/<owner>__<name>/                           one clone per Loc-Bench repo, holding every base_commit
#   <root>/repos/<owner>__<name>/                                    the clone pool the mined sets (tune, dev, fresh*) check out from
#   <root>/tune/                                                     mine.py candidates, build_tune.py / freeze_tune.py output
#   <root>/tune/frozen/{datasets,repos}                              the harness layout for tune (datasets/ holds the alias name)
#   <root>/dev/frozen/{datasets,repos}                               the same for the dev set (dev/build_rows.py writes it)
#   <root>/heldout/<name>/dataset/*.json                             held-out sets (fresh, fresh2, fresh3): rows only, for exclusion
#   <root>/pairs/                                                    fetch_pairs.py output (sel.json, pairs.jsonl) and ext/
#   <root>/clones/, <root>/eval_slots/, <root>/indexes/              eval.py scratch, its machine-wide run cap, prebuilt indexes
import os

ROOT = os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) )


def at( var, *rel ):
    """the path in env var VAR when it is set and non-empty, else <root>/rel..."""
    return os.environ.get( var ) or os.path.join( ROOT, *rel )


LOCBENCH = at( "EVAL_FROZEN", "locbench" )
LOCBENCH_ROWS = os.path.join( LOCBENCH, "datasets", "rows_czlll__Loc-Bench_V1_test_560.json" )
REPOS = at( "LEARNED_REPOS", "repos" )
TUNE = at( "LEARNED_TUNE", "tune" )
TUNE_ROWS = at( "LEARNED_TUNE_ROWS", "tune", "rows_ripwire_tune_v073_2070.json" )
DEV = at( "LEARNED_DEV", "dev" )
HELDOUT = at( "LEARNED_HELDOUT", "heldout" )
PAIRS = at( "LEARNED_PAIRS", "pairs" )
CLONES = at( "EVAL_CLONES", "clones" )
SLOTS = at( "EVAL_SLOT_DIR", "eval_slots" )
INDEX_FALLBACK = at( "EVAL_INDEX_FALLBACK", "indexes", "base" )
# EVAL_INDEX_DIRS: prebuilt index sets eval.py may read, in preference order (os.pathsep-separated). Empty: none, so every
# instance is indexed from scratch by the binary under test (slower, same answers).
INDEX_DIRS = [ d for d in os.environ.get( "EVAL_INDEX_DIRS", "" ).split( os.pathsep ) if d ]


def free_bytes( path ):
    """free disk at PATH, or at its nearest existing parent (the path may not exist yet)"""
    p = os.path.abspath( path )
    while not os.path.exists( p ) and os.path.dirname( p ) != p:
        p = os.path.dirname( p )
    import shutil
    return shutil.disk_usage( p ).free
