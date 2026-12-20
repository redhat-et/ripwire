#!/usr/bin/env python3
# worker.py — one repo group of the parallel evaluator. Runs the UNMODIFIED harness main() (frozen copy in ./harness,
# sha256 36247da9cfecda06…) under sidecar_run.py's recorders, exactly like sidecar_run.py does, with two pass-through
# substitutions that touch neither the query nor the scoring:
#   * fetch_rows  → the frozen 560 rows filtered to this group's ids (row order kept)
#   * checkout    → OFFLINE checkout inside a private APFS clone of the frozen repo (no `git fetch`; the frozen clones
#                   already hold every base_commit), and an APFS clone of the instance's prebuilt rich index into the
#                   private work dir (ripwire REWRITES the --cache blob, so the frozen one must never be passed in place)
# usage: RIPWIRE=<bin> worker.py <ids-file> <private-work-dir> <out.json> <sidecar.json>
import json, os, pathlib, shutil, subprocess, sys
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP

HERE = os.path.dirname( os.path.abspath( __file__ ) )
FROZEN = pathlib.Path( LP.LOCBENCH )
INDEX_SRC = pathlib.Path( os.environ.get( "EVAL_INDEX_DIR" ) or LP.INDEX_FALLBACK )   # where prebuilt indexes are read from (eval.py sets it)
INDEX_FALLBACK = pathlib.Path( LP.INDEX_FALLBACK )          # EVAL_INDEX_FALLBACK: the baseline-format indexes (may be absent)
INDEX_SAVE = os.environ.get( "EVAL_SAVE_INDEX_DIR", "" )                                     # optional: keep (re)built indexes here
ROWS_NAME = os.environ.get( "EVAL_ROWS_NAME", "rows_czlll__Loc-Bench_V1_test_560.json" )

sys.path.insert( 0, os.path.join( HERE, "harness" ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "locbench" ) )   # bench/locbench/run_locbench.py (the frozen harness, sha256 36247da9…)
import run_locbench as R            # frozen copy; RIPWIRE env is read at import
import sidecar_run as SC            # patches R with the pass-through recorders

ids_file, work, out_json, side_json = sys.argv[1:5]
IDS = { l.strip() for l in open( ids_file ) if l.strip() }
work = pathlib.Path( work )
( work / "datasets" ).mkdir( parents=True, exist_ok=True )
( work / "indexes" ).mkdir( parents=True, exist_ok=True )
( work / "repos" ).mkdir( parents=True, exist_ok=True )
rows_dst = work / "datasets" / ROWS_NAME
if not rows_dst.exists():
    subprocess.run( [ "cp", "-c", str( FROZEN / "datasets" / ROWS_NAME ), str( rows_dst ) ], check=True )

# Pure speed-up, same values: the harness calls os.path.realpath once per candidate ROW (48k rows → 650k lstat calls on a
# django instance, 3 of its 9 seconds). Memoize per path string; the memo is dropped at every checkout, and the tree does
# not change between a checkout and the scoring of that instance.
_rp, _rp_memo = os.path.realpath, {}
def _realpath_memo( p, *a, **k ):
    if a or k or not isinstance( p, str ): return _rp( p, *a, **k )
    r = _rp_memo.get( p )
    if r is None: r = _rp_memo[p] = _rp( p )
    return r
os.path.realpath = _realpath_memo

_fetch = R.fetch_rows
def fetch_rows( dataset, config, split, n, cache_dir ):
    return [ r for r in _fetch( dataset, config, split, n, cache_dir ) if r["instance_id"] in IDS ]

ID_OF = {}   # (repo, base_commit) → [instance ids]   (main() calls checkout(repo, bc, …) right before it needs the index)
for r in json.load( open( rows_dst ) ):
    if r["instance_id"] in IDS: ID_OF.setdefault( ( r["repo"], r["base_commit"] ), [] ).append( r["instance_id"] )

CARRY = not os.environ.get( "EVAL_NO_CARRY" )
def head12( path ):
    with open( path, "rb" ) as fh: return fh.read( 12 )

SAVE_SKIPPED = [ 0 ]   # blobs the disk guard did not save (each may be dropped from the work dir before the next save)
def save_indexes():
    if not INDEX_SAVE: return
    if LP.free_bytes( INDEX_SAVE ) < float( os.environ.get( "EVAL_SAVE_MIN_FREE_GB", "9.5" ) ) * 2**30:   # disk guard: stop growing the saved set
        n = sum( 1 for _ in ( work / "indexes" ).glob( "*.rich.ripwirecache" ) )
        if n: SAVE_SKIPPED[0] += n; print( f"# save skipped by the disk guard: {n} blob(s) not saved to {INDEX_SAVE}", file=sys.stderr )
        return
    os.makedirs( INDEX_SAVE, exist_ok=True )
    for f in ( work / "indexes" ).glob( "*.rich.ripwirecache" ):
        tmp = os.path.join( INDEX_SAVE, f".{f.name}.{os.getpid()}.tmp" )
        subprocess.run( [ "cp", "-c", str( f ), tmp ], check=True ); os.replace( tmp, os.path.join( INDEX_SAVE, f.name ) )

def checkout( repo, base_commit, repos_dir, history_depth=1 ):
    assert history_depth == 1
    _rp_memo.clear()
    name = repo.replace( "/", "__" )
    dst = repos_dir / name
    if not dst.exists():
        for other in repos_dir.iterdir(): shutil.rmtree( other, ignore_errors=True )     # one repo clone at a time per worker
        src = FROZEN / "repos" / name
        if not ( src / ".git" ).exists(): return None
        subprocess.run( [ "cp", "-cR", str( src ), str( dst ) ], check=True )            # APFS copy-on-write clone
    marker = dst / f".ripwire_at_{base_commit}"
    if not marker.exists():
        co = R.sh( [ "git", "checkout", "-q", "-f", base_commit ], cwd=dst )
        R.sh( [ "git", "clean", "-qfdx" ], cwd=dst )
        if co.returncode != 0:
            print( f"# OFFLINE CHECKOUT FAIL {repo}@{base_commit}: {(co.stderr or '').strip()[:300]}", file=sys.stderr )
            return None
        for old in dst.glob( ".ripwire_at_*" ): old.unlink()
        marker.write_text( "" )
    head = R.sh( [ "git", "rev-parse", "HEAD" ], cwd=dst ).stdout.strip()
    if head != base_commit:
        print( f"# HEAD MISMATCH {repo}: {head} != {base_commit}", file=sys.stderr ); return None
    # private copy of this instance's prebuilt index (the previous instance's copy is dropped: bounded disk)
    # CARRY (default on; EVAL_NO_CARRY=1 disables): when this binary REJECTED the prebuilt blob's format and rewrote it in
    # its own (the 12-byte header magic/kCacheVersion/parserVer now differs from the prebuilt one), the next instance of
    # the same repo is seeded from that rewritten blob instead of a prebuilt one it would reject again — ripwire then
    # re-parses only the files that differ between the two commits instead of the whole repo. A binary that accepts the
    # prebuilt format (the frozen baseline binary) never takes this path: it always gets the instance's own prebuilt blob.
    save_indexes()
    prev = sorted( ( work / "indexes" ).glob( "*.rich.ripwirecache" ) )
    keep = set()
    for iid in ID_OF.get( ( repo, base_commit ), [] ):
        fn = iid.replace( "/", "__" ) + ".rich.ripwirecache"
        src, dstf = INDEX_SRC / fn, work / "indexes" / fn
        if not src.exists(): src = INDEX_FALLBACK / fn          # e.g. an id the per-binary index set does not cover
        keep.add( dstf )
        if dstf.exists(): continue
        seed = None
        if CARRY and prev:
            want = head12( src ) if src.exists() else None
            seed = next( ( p for p in prev if head12( p ) != want ), None )
        if seed is not None: subprocess.run( [ "cp", "-c", str( seed ), str( dstf ) ], check=True )
        elif src.exists():   subprocess.run( [ "cp", "-c", str( src ), str( dstf ) ], check=True )
    for old in ( work / "indexes" ).iterdir():
        if old not in keep: old.unlink()
    return dst

R.fetch_rows, R.checkout = fetch_rows, checkout

# ── fn073 EXTENSION (records only; scoring untouched): after the for-arm's 200-row candidates call, run the SAME flags with an
#    exhaustive --top-k and record the deep list: gold deep ranks, the root attributes, the top 300 rows, and every deep row
#    from a file that appears in the top 50 or is a gold file. Written to <side.json>.ext.json.
import xml.etree.ElementTree as ET
EXT = {}
_run_ctx = R.run_ctx
S2DUMP = os.environ.get( "EVAL_S2DUMP" )   # records only: a directory; each instance's 200-row --for call writes its stage-2 graph dump there
S2FEAT = os.environ.get( "EVAL_S2FEAT" )   # records only: a directory; each instance's 200-row --for call writes its stage-2 feature rows there
# {instance_id: model file}: the instance's OUT-OF-FOLD stage-2 tree table (RIPWIRE_STAGE2_MODEL), for every --for call of that instance
S2MODELS = json.load( open( os.environ["EVAL_S2MODELS"] ) ) if os.environ.get( "EVAL_S2MODELS" ) else None
# a GLOBAL RIPWIRE_STAGE2_MODEL (one table for every instance) is captured here and restored after each call; it used to be
# popped after the first call, so every later call silently ran the hand blend (12-16: runs/lb_q*_learn were hand-blend runs)
# (S2ENV0 below). The caller's own RIPWIRE_STAGE2_DUMP / RIPWIRE_STAGE2_FEATURES are restored the same way: popping them would drop
# them for every later call, e.g. the scoring --for after the harness's universe --query.
S2ENV0 = { k: os.environ.get( k ) for k in ( "RIPWIRE_STAGE2_DUMP", "RIPWIRE_STAGE2_FEATURES", "RIPWIRE_STAGE2_MODEL" ) }
def _restore_s2env():
    for k, v in S2ENV0.items():
        if v is None: os.environ.pop( k, None )
        else: os.environ[k] = v
def run_ctx( repo_path, flags, timeout=600 ):
    try:
        return _run_ctx_rec( repo_path, flags, timeout )
    finally:
        _restore_s2env()
def _run_ctx_rec( repo_path, flags, timeout ):
    isfor = any( f.startswith( "--for=" ) for f in flags ) and SC.CUR["id"]
    if S2DUMP and isfor:
        os.environ["RIPWIRE_STAGE2_DUMP"] = os.path.join( S2DUMP, SC.CUR["id"].replace( "/", "__" ) + ".tsv" )
    if S2FEAT and isfor:
        os.environ["RIPWIRE_STAGE2_FEATURES"] = os.path.join( S2FEAT, SC.CUR["id"].replace( "/", "__" ) + ".tsv" )
    if S2MODELS is not None and isfor and SC.CUR["id"] in S2MODELS:   # an instance with no dump never reached stage 2: no model
        os.environ["RIPWIRE_STAGE2_MODEL"] = S2MODELS[SC.CUR["id"]]
    out = _run_ctx( repo_path, flags, timeout )
    os.environ.pop( "RIPWIRE_STAGE2_DUMP", None )       # the deep call below writes no dump (the model stays active for it)
    os.environ.pop( "RIPWIRE_STAGE2_FEATURES", None )
    if any( f.startswith( "--for=" ) for f in flags ) and "--format=candidates" in flags and "--top-k=200" in flags and SC.CUR["id"]:
        iid = SC.CUR["id"]
        deep_flags = [ ( "--top-k=1000000000" if f == "--top-k=200" else f ) for f in flags ]
        xml, wall, rc = _run_ctx( repo_path, deep_flags, timeout )
        try:
            root = ET.fromstring( xml ) if rc == 0 else None
        except ET.ParseError:
            root = None
        if root is None:   # the deep record failed: no ext entry for this instance (never an empty ranking); the scored result stands
            print( f"# DEEP RECORD FAIL {iid}: rc={rc}; no ext entry written", file=sys.stderr )
            return out
        base = os.path.realpath( repo_path ); rows = []
        for c in root.findall( "cand" ):
            raw = c.attrib.get( "p", "" )
            path = os.path.relpath( os.path.realpath( raw if os.path.isabs( raw ) else os.path.join( base, raw ) ), base ).replace( os.sep, "/" )
            rows.append( dict( path=path, name=c.attrib.get( "n", "" ), canon=c.attrib.get( "id", "" ), k=c.attrib.get( "k", "" ),
                               s=float( c.attrib.get( "s", "0" ) ), l=int( c.attrib.get( "l", "0" ) ) ) )
        universe_files = sorted( { r["path"] for r in rows } )
        gold = SC.SIDE[iid]["gold_funcs"]
        granks = R.func_ranks( rows, gold, universe_files ) if gold else []
        top_files = []
        for r in rows[:50]:
            if r["path"] not in top_files: top_files.append( r["path"] )
        keepf = set( top_files ) | { R.norm_path( g[0] ) for g in gold }
        keep = [ [ i, r["path"], r["name"], r["canon"], r["k"], r["s"], r["l"] ] for i, r in enumerate( rows ) if i < 300 or r["path"] in keepf ]
        EXT[iid] = dict( attrs=dict( root.attrib ), n=len( rows ), gold_deep_ranks=granks, rows=keep, deep_wall=round( wall, 4 ) )
    return out
R.run_ctx = run_ctx

if os.environ.get( "EVAL_INDEX_ONLY" ):
    # INDEX PREBUILD ONLY: no issue text, no query from the dataset, no scoring, no result of any kind — just bring each
    # instance's blob to this binary's format for the instance's tree (same --for/--cache flag shape the harness uses, with
    # a fixed dummy query) and save it.
    n = 0
    for r in json.load( open( rows_dst ) ):
        if r["instance_id"] not in IDS: continue
        rp = checkout( r["repo"], r["base_commit"], work / "repos" )
        if rp is None: raise SystemExit( f"{r['instance_id']}: CHECKOUT FAIL" )
        blob = work / "indexes" / ( r["instance_id"].replace( "/", "__" ) + ".rich.ripwirecache" )
        if blob.exists(): _, _, rc = R.run_ctx( rp, [ "--for=index prebuild", "--top-k=200", "--format=candidates", f"--cache={blob}" ] )
        else:             _, _, rc = R.run_ctx( rp, [ "--index-out=" + str( blob )[: -len( ".rich.ripwirecache" )], "--top-k=1", "--no-cache" ] )
        if rc != 0 or not blob.exists(): raise SystemExit( f"{r['instance_id']}: INDEX FAIL rc={rc}" )
        n += 1
    save_indexes()
    json.dump( dict( indexed=n, save_skipped=SAVE_SKIPPED[0] ), open( out_json, "w" ) ); json.dump( {}, open( side_json, "w" ) )
    sys.exit( 0 )

sys.argv = [ "run_locbench.py", "--n", os.environ.get( "EVAL_N", "560" ), "--arms", "for", "--work-dir", str( work ), "--json-out", out_json, "--verbose" ]
if os.environ.get( "EVAL_QUERY_CHARS" ):   # inert when unset (the harness's 1,200-char prefix). Owner 2026-12-15: the FULL issue is ripwire's evaluated query from now on (EVAL_QUERY_CHARS=1000000); every report also carries the 1,200 number for continuity with published results
    sys.argv += [ "--query-chars", str( int( os.environ["EVAL_QUERY_CHARS"] ) ) ]
try:
    R.main()
    save_indexes()
finally:
    for rec in SC.SIDE.values():
        rec.pop( "universe_files", None ); rec.pop( "_uni_seen", None )
    with open( side_json, "w" ) as fh: json.dump( SC.SIDE, fh )
    with open( side_json + ".ext.json", "w" ) as fh: json.dump( EXT, fh )
