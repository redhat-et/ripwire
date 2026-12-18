#!/usr/bin/env python3
# eval.py — parallel LocBench evaluator over the FROZEN inputs (the research harness of the learned tables, copied unchanged in behaviour).
#   eval.sh <ripwire-binary> <ids-file> <out-prefix> [workspace-name]
# writes <out-prefix>.json (harness --json-out shape, merged) and <out-prefix>_sidecar.json (sidecar_run.py shape).
# env: EVAL_JOBS (default 4 parallel workers), EVAL_INDEX_DIR (prebuilt indexes; default the frozen baseline ones),
#      EVAL_SAVE_INDEX_DIR (keep the indexes this binary (re)wrote there), EVAL_KEEP=1 (keep the scratch clones).
# Never writes under EVAL_FROZEN. Scratch: EVAL_CLONES/<workspace>/_eval_<pid>/. Every location: ../learned_paths.py.
import concurrent.futures, json, os, shutil, subprocess, sys, time
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP

HERE = os.path.dirname( os.path.abspath( __file__ ) )
FROZEN = LP.LOCBENCH
CLONES = LP.CLONES
if len( sys.argv ) < 4: raise SystemExit( __doc__ or "usage: eval.sh <ripwire-binary> <ids-file> <out-prefix> [workspace-name]" )
binary, ids_file, prefix = os.path.abspath( sys.argv[1] ), sys.argv[2], os.path.abspath( sys.argv[3] )
ws = sys.argv[4] if len( sys.argv ) > 4 else os.path.basename( prefix )
jobs = int( os.environ.get( "EVAL_JOBS", "4" ) )
if not os.access( binary, os.X_OK ): raise SystemExit( f"not an executable: {binary}" )

ids = [ l.strip() for l in open( ids_file ) if l.strip() ]
rows = json.load( open( os.path.join( FROZEN, "datasets", os.environ.get( "EVAL_ROWS_NAME", "rows_czlll__Loc-Bench_V1_test_560.json" ) ) ) )
by = { r["instance_id"]: r for r in rows }
missing = [ i for i in ids if i not in by ]
if missing: raise SystemExit( f"unknown instance ids: {missing[:5]}" )
if len( set( ids ) ) != len( ids ): raise SystemExit( "duplicate ids in the id file" )
by_repo = {}
for i in ids: by_repo.setdefault( by[i]["repo"], [] ).append( i )
# One task = one repo's instances, in chunks of <= EVAL_CHUNK (default 8) so a 35-instance repo is not the long pole;
# every chunk gets its own private clone. Chunk membership never changes a result (each instance is scored alone).
chunk = int( os.environ.get( "EVAL_CHUNK", "8" ) )
groups = {}
for repo, lst in by_repo.items():
    for c in range( 0, len( lst ), chunk ): groups[( repo, c // chunk )] = lst[c:c + chunk]
order = sorted( groups, key=lambda r: ( -len( groups[r] ), r ) )          # biggest chunks first

# ── machine-wide cap: at most EVAL_SLOTS (default 4) eval RUNS at once, each with its own `jobs` workers. mkdir locks
#    with stale-pid reclaim (the buildslot.sh scheme); a queued run prints "waiting for eval slot" and waits.
import atexit, signal
SLOT_DIR = LP.SLOTS; os.makedirs( SLOT_DIR, exist_ok=True )   # the machine-wide cap, shared by every eval.py run that names the same EVAL_SLOT_DIR
MAX_RUNS = int( os.environ.get( "EVAL_SLOTS", "4" ) )
MIN_FREE_GB = float( os.environ.get( "EVAL_MIN_FREE_GB", "8" ) )
def free_gb_now(): return LP.free_bytes( CLONES ) / 2**30   # nearest existing parent: a fresh data root has no clones/ yet
# Priority WITHIN the cap (never a 5th run): a run started with EVAL_PRIORITY=1 (Lane 0's shared reference) registers
# its pid in slots/priority; while that pid is alive and still queued, other queued runs leave freed slots to it.
PRIO_FILE = os.path.join( SLOT_DIR, "priority" )
def priority_waiter():
    try: pid = int( open( PRIO_FILE ).read().strip() )
    except Exception: return None
    try: os.kill( pid, 0 ); return pid
    except ProcessLookupError:
        try: os.unlink( PRIO_FILE )
        except OSError: pass
        return None
    except PermissionError: return pid
def take_slot():
    said = 0.0
    mine = os.environ.get( "EVAL_PRIORITY" ) == "1"
    if mine and priority_waiter() is None: open( PRIO_FILE, "w" ).write( str( os.getpid() ) )
    while True:
        pw = priority_waiter()
        for n in range( 1, MAX_RUNS + 1 ):
            if pw is not None and pw != os.getpid(): break                  # a priority run is queued: leave the slot to it
            d = os.path.join( SLOT_DIR, f"slot{n}" )
            if os.path.isdir( d ):
                try: pid = int( open( os.path.join( d, "pid" ) ).read().strip() )
                except Exception: pid = None
                alive = False
                if pid:
                    try: os.kill( pid, 0 ); alive = True
                    except ProcessLookupError: alive = False
                    except PermissionError: alive = True
                # a slot dir with no pid file yet is a holder mid-acquire: reclaim it only once it is >60 s old
                stale = ( pid is not None and not alive ) or ( pid is None and time.time() - os.path.getmtime( d ) > 60 )
                if stale: shutil.rmtree( d, ignore_errors=True )
            try: os.mkdir( d )
            except FileExistsError: continue
            open( os.path.join( d, "pid" ), "w" ).write( str( os.getpid() ) )
            open( os.path.join( d, "cmd" ), "w" ).write( " ".join( sys.argv ) )
            if priority_waiter() == os.getpid():
                try: os.unlink( PRIO_FILE )
                except OSError: pass
            return d
        if time.time() - said > 30:
            print( f"# waiting for eval slot ({MAX_RUNS} eval runs already active machine-wide) …", file=sys.stderr, flush=True ); said = time.time()
        time.sleep( 5 )
def wait_for_disk( what ):
    said = 0.0
    while free_gb_now() < MIN_FREE_GB:
        if time.time() - said > 30:
            print( f"# waiting for disk: {free_gb_now():.1f} GiB free < {MIN_FREE_GB:g} GiB ({what}) …", file=sys.stderr, flush=True ); said = time.time()
        time.sleep( 10 )
slot = take_slot()
scratch = os.path.join( CLONES, ws, f"_eval_{os.getpid()}_{int( time.time() )}" )
def release():
    shutil.rmtree( slot, ignore_errors=True )
    if not os.environ.get( "EVAL_KEEP" ) and not globals().get( "_keep_scratch" ): shutil.rmtree( scratch, ignore_errors=True )
atexit.register( release )
def _die( signum, frame ): raise SystemExit( f"eval interrupted by signal {signum}" )
signal.signal( signal.SIGTERM, _die ); signal.signal( signal.SIGINT, _die ); signal.signal( signal.SIGHUP, _die )
wait_for_disk( "before start" )
os.makedirs( scratch )
os.makedirs( os.path.dirname( prefix ) or ".", exist_ok=True )
free_gb = free_gb_now()
ver = subprocess.run( [ binary, "--version" ], capture_output=True, text=True ).stdout.strip()

# ── which prebuilt index set can THIS binary read? The --cache blob header is (magic, kCacheVersion, parserVer): a binary
#    rejects any other stamp and re-parses the whole repo. Stamp a 1-file probe index with the binary, then use the first
#    index dir whose blobs carry the same 12 bytes. EVAL_INDEX_DIR overrides. No match → the baseline snapshot (the
#    worker's CARRY path then re-parses once per repo chunk, not once per instance).
INDEX_DIRS = LP.INDEX_DIRS   # EVAL_INDEX_DIRS, preference order; empty = index every instance from scratch
def head12( path ):
    with open( path, "rb" ) as fh: return fh.read( 12 )
def binary_stamp():
    d = os.path.join( scratch, "probe" ); os.makedirs( os.path.join( d, "src" ) ); os.makedirs( os.path.join( d, "tmp" ) )
    open( os.path.join( d, "src", "a.py" ), "w" ).write( "def probe():\n    return 1\n" )
    subprocess.run( [ binary, os.path.join( d, "src" ), "--index-out=" + os.path.join( d, "idx" ), "--top-k=1", "--no-cache" ],
                    capture_output=True, text=True, env=dict( os.environ, TMPDIR=os.path.join( d, "tmp" ) + "/" ) )
    f = os.path.join( d, "idx.rich.ripwirecache" )
    st = head12( f ) if os.path.exists( f ) else None
    shutil.rmtree( d, ignore_errors=True )
    return st
stamp = binary_stamp()
index_dir = os.environ.get( "EVAL_INDEX_DIR", "" )
if not index_dir:
    index_dir = INDEX_DIRS[-1] if INDEX_DIRS else LP.INDEX_FALLBACK
    for cand in INDEX_DIRS:
        probe = next( ( os.path.join( cand, i.replace( "/", "__" ) + ".rich.ripwirecache" ) for i in ids
                        if os.path.exists( os.path.join( cand, i.replace( "/", "__" ) + ".rich.ripwirecache" ) ) ), None )
        if probe and stamp is not None and head12( probe ) == stamp: index_dir = cand; break
stamp_txt = "?" if stamp is None else "cacheVersion=%d parserVer(rich)=%d" % ( int.from_bytes( stamp[4:8], "little" ), int.from_bytes( stamp[8:12], "little" ) )
print( f"# eval: {len( ids )} ids, {len( by_repo )} repos in {len( groups )} chunks, {jobs} workers, binary={binary}\n# {ver}\n# scratch={scratch} free={free_gb:.1f}GiB\n# binary index stamp: {stamp_txt}; prebuilt indexes read from {index_dir}", file=sys.stderr )

def run_group( k ):
    repo = order[k]
    wd = os.path.join( scratch, f"g{k:03d}" ); os.makedirs( wd )
    idf = os.path.join( wd, "ids.txt" ); open( idf, "w" ).write( "\n".join( groups[repo] ) + "\n" )
    wait_for_disk( f"before chunk {k+1}" )
    tmp = os.path.join( wd, "tmp" ); os.makedirs( tmp )                     # private TMPDIR: ripwire's own cache ladder lands here and dies with the chunk
    env = dict( os.environ, RIPWIRE=binary, TMPDIR=tmp + "/", EVAL_INDEX_DIR=index_dir )
    t0 = time.time()
    p = subprocess.run( [ sys.executable, os.path.join( HERE, "worker.py" ), idf, os.path.join( wd, "work" ),
                          os.path.join( wd, "out.json" ), os.path.join( wd, "side.json" ) ], env=env, capture_output=True, text=True )
    open( os.path.join( wd, "stderr.log" ), "w" ).write( p.stderr ); open( os.path.join( wd, "stdout.log" ), "w" ).write( p.stdout )
    open( os.path.join( wd, "rc" ), "w" ).write( f"{p.returncode}\n" )   # merge_groups.py recovers only groups whose worker exited 0
    ok = p.returncode == 0 and os.path.exists( os.path.join( wd, "out.json" ) )
    res = None
    if ok:
        res = ( json.load( open( os.path.join( wd, "out.json" ) ) ), json.load( open( os.path.join( wd, "side.json" ) ) ) )
        if not os.environ.get( "EVAL_INDEX_ONLY" ):   # an index-only worker writes no scoring extension
            EXTALL.update( json.load( open( os.path.join( wd, "side.json.ext.json" ) ) ) )
        if not os.environ.get( "EVAL_KEEP" ):
            shutil.rmtree( os.path.join( wd, "work" ), ignore_errors=True ); shutil.rmtree( tmp, ignore_errors=True )
    print( f"# [{k+1}/{len( order )}] {repo[0]}#{repo[1]} n={len( groups[repo] )} {'ok' if ok else 'FAIL rc=' + str( p.returncode )} {time.time()-t0:.1f}s", file=sys.stderr )
    return repo, ok, res, p.stderr[-1500:]

EXTALL = {}
t0 = time.time()
with concurrent.futures.ThreadPoolExecutor( max_workers=jobs ) as ex:
    results = list( ex.map( run_group, range( len( order ) ) ) )
fails = [ ( r, err ) for r, ok, _, err in results if not ok ]
if fails:
    for r, err in fails: print( f"\n### FAILED GROUP {r}\n{err}", file=sys.stderr )
    for k in range( len( order ) ):                                          # keep the logs, drop the heavy clones
        shutil.rmtree( os.path.join( scratch, f"g{k:03d}", "work" ), ignore_errors=True ); shutil.rmtree( os.path.join( scratch, f"g{k:03d}", "tmp" ), ignore_errors=True )
    _keep_scratch = True
    raise SystemExit( f"eval FAILED: {len( fails )} repo group(s) failed; nothing written; logs kept under {scratch}" )

if os.environ.get( "EVAL_INDEX_ONLY" ):
    skipped = sum( r[2][0].get( "save_skipped", 0 ) for r in results )
    print( f"# index-only: {sum( r[2][0]['indexed'] for r in results )} of {len( ids )} blobs brought to this binary's format in {time.time()-t0:.0f}s"
           f" → {os.environ.get( 'EVAL_SAVE_INDEX_DIR', '(not saved: EVAL_SAVE_INDEX_DIR unset)' )}; no query, no scoring, no result files", file=sys.stderr )
    if skipped:
        print( f"# index-only: {skipped} save(s) SKIPPED by the EVAL_SAVE_MIN_FREE_GB disk guard: the saved set is incomplete", file=sys.stderr ); sys.exit( 3 )
    sys.exit( 0 )

merged, side = None, {}
inst = []
for _, _, ( run, sd ), _ in results:
    side.update( sd ); inst += run["instances"]
    if merged is None: merged = { k: v for k, v in run.items() if k != "instances" }
    else:
        merged["n_scored"] += run["n_scored"]
        for sect in ( "skipped", "coverage" ):
            for k, v in run[sect].items(): merged[sect][k] += v
        for arm, acc in run["arms"].items():
            for k, v in acc.items(): merged["arms"][arm][k] += v
pos = { r["instance_id"]: n for n, r in enumerate( rows ) }
inst.sort( key=lambda i: pos[i["instance_id"]] )
merged["instances"] = inst
wall = time.time() - t0
merged["eval_meta"] = dict( binary=binary, version=ver, ids_file=os.path.abspath( ids_file ), n_ids=len( ids ), jobs=jobs,
                            index_dir=index_dir, index_stamp=stamp_txt, wall_seconds=round( wall, 1 ) )
side = { i: side[i] for i in sorted( side, key=lambda i: pos[i] ) }
json.dump( merged, open( prefix + ".json", "w" ), indent=2 )
json.dump( side, open( prefix + "_sidecar.json", "w" ) )
json.dump( EXTALL, open( prefix + "_ext.json", "w" ) )
if not os.environ.get( "EVAL_KEEP" ):
    shutil.rmtree( scratch, ignore_errors=True )
    try: os.rmdir( os.path.join( CLONES, ws ) )
    except OSError: pass
m = merged["arms"]["for"]; n = m["n"] or 1
unscored = sorted( set( ids ) - { i["instance_id"] for i in inst } )
print( f"# done {len( inst )}/{len( ids )} scored in {wall:.0f}s; harness-strict file@10 {100.0*m['f10']/n:.1f}% covered-func@10 {100.0*m['fn10']/n:.1f}%"
       + ( f"; UNSCORED (no indexable gold): {unscored}" if unscored else "" ), file=sys.stderr )
print( f"wrote {prefix}.json {prefix}_sidecar.json" )
