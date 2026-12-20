#!/usr/bin/env python3
# given_dump_run.py — the learned --given's training/eval dumps, written BY THE BINARY (RIPWIRE_GIVEN_FEATURES), on a dev split.
# Derived from coedit/dev_given_run.py (same checkout / index / --for call shape), the pgiven.py / Lgiven.py anchor protocol:
#   per instance with >= 2 distinct gold functions: index once (--no-cache), the plain deep --for list on the full issue
#   (whitespace-collapsed problem_statement), then for each distinct anchor:
#     P  the best-ranked gold fn/method row whose file is in the plain answer's top-10 files (distinct files of its first 50 rows),
#        on issues whose top-10 files hold >= 2 gold functions (Lbuild.py's P);
#     L  the best-ranked gold fn/method row anywhere in the first 300 rows (Lbuild.py's L, the LocBench pin);
#   `--for=<issue> --given=<anchor>` with RIPWIRE_GIVEN_FEATURES=<feat>/<iid>__<n>.tsv and RIPWIRE_GIVEN_LEARNED=0 (the dump does not
#   depend on the scorer; the C_for answer is kept for the replay check).
# Kept per instance: plain rows at position < 300 and every row of a gold file: [pos, path, canon, kind, name, line]; the C_for --given
# answer's first 60 rows; walls. Checkouts: a private APFS clone of the shared repo under _scratch (shared repos never written).
#   given_dump_run.py BIN IDS_FILE OUT_DIR [JOBS<=3]
import json, os, shutil, subprocess, sys, time, collections, queue, threading, xml.etree.ElementTree as ET
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
H = os.path.dirname( os.path.abspath( __file__ ) ) + "/"
ROWS = os.path.join( LP.DEV, "frozen", "ds", "rows_dev_mined.json" )
REPOS = os.path.join( LP.DEV, "frozen", "repos", "" )
BIN, IDS, OUT = os.path.abspath( sys.argv[1] ), sys.argv[2], sys.argv[3].rstrip( "/" ) + "/"
JOBS = min( 3, int( sys.argv[4] ) if len( sys.argv ) > 4 else 3 )
MIN_FREE_GB = float( os.environ.get( "EVAL_MIN_FREE_GB", "12" ) )
SCR = H + f"_scratch/{os.getpid()}/"   # per invocation: two dumps never share (or remove) each other's clones
FEAT = OUT + "feat/"
os.makedirs( FEAT, exist_ok=True ); os.makedirs( SCR, exist_ok=True )
row_by = { r["instance_id"]: r for r in json.load( open( ROWS ) ) }
def qual( path, name, canon ):
    parts = canon.split( "::" ); q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
def gold_fns( iid ):
    out = []
    for e in row_by[iid]["edit_functions"]:
        if ":" not in e: continue
        f, q = e.split( ":", 1 ); q = q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
        if f + ":" + q not in out: out.append( f + ":" + q )
    return out
ids = [ l.strip() for l in open( IDS ) if l.strip() and l.strip() in row_by ]
ids = [ i for i in ids if len( gold_fns( i ) ) >= 2 ]
if os.environ.get( "DEV_LIMIT" ): ids = ids[: int( os.environ["DEV_LIMIT"] )]
def query_full( iid ): return " ".join( row_by[iid]["problem_statement"].split() )
def sel_of( path, canon ): return canon if canon.startswith( path + "::" ) else f"{path}:{canon}"
def free_gb(): return shutil.disk_usage( H ).free / 2**30
def sh( args, cwd=None, env=None, timeout=1800 ): return subprocess.run( args, cwd=cwd, env=env, capture_output=True, text=True, timeout=timeout )
def run_for( repo, blob, q, env, given=None, topk="1000000000" ):
    args = [ BIN, repo, f"--for={q}", f"--top-k={topk}", "--format=candidates", f"--cache={blob}" ] + ( [ f"--given={given}" ] if given else [] )
    t0 = time.perf_counter(); r = sh( args, env=env, timeout=900 ); wall = time.perf_counter() - t0
    if r.returncode != 0: raise RuntimeError( f"rc={r.returncode} {r.stderr[-400:]}" )
    root = ET.fromstring( r.stdout ); base = os.path.realpath( repo ); rows = []
    for c in root.findall( "cand" ):
        raw = c.attrib.get( "p", "" )
        path = os.path.relpath( os.path.realpath( raw if os.path.isabs( raw ) else os.path.join( base, raw ) ), base ).replace( os.sep, "/" )
        rows.append( ( path, c.attrib.get( "id", "" ), c.attrib.get( "k", "" ), c.attrib.get( "n", "" ), int( c.attrib.get( "l", "0" ) ) ) )
    return rows, wall
def top10( rows ):
    fs = []
    for r in rows[:50]:
        if r[0] not in fs: fs.append( r[0] )
    return fs[:10]
def key( r ): return r[0] + ":" + qual( r[0], r[1].split( "::" )[-1], r[1] )
def anchors( iid, rows ):
    G = set( gold_fns( iid ) ); U = top10( rows ); out = collections.OrderedDict()
    if sum( 1 for g in G if g.split( ":", 1 )[0] in U ) >= 2:
        a = next( ( r for r in rows if r[2] in ( "fn", "method" ) and r[0] in U and key( r ) in G ), None )
        if a is not None: out.setdefault( ( a[0], a[1] ), [] ).append( "P" )
    a = next( ( r for r in rows[:300] if r[2] in ( "fn", "method" ) and key( r ) in G ), None )
    if a is not None: out.setdefault( ( a[0], a[1] ), [] ).append( "L" )
    return out
def do_repo( job ):
    repo, lst, w = job
    name = repo.replace( "/", "__" ); wd = os.path.join( SCR, f"w{w}" ); dst = os.path.join( wd, name ); tmp = os.path.join( wd, "tmp" )
    todo = [ i for i in lst if not os.path.exists( OUT + i + ".json" ) ]
    if not todo: return repo, 0, ""
    os.makedirs( wd, exist_ok=True )
    for other in os.listdir( wd ):
        if other not in ( name, "tmp" ): shutil.rmtree( os.path.join( wd, other ), ignore_errors=True )
    while free_gb() < MIN_FREE_GB:
        print( f"# waiting for disk ({free_gb():.1f} GiB free)", file=sys.stderr, flush=True ); time.sleep( 30 )
    if not os.path.exists( dst ):
        r = sh( [ "cp", "-cR", REPOS + name, dst ] )
        if r.returncode != 0: return repo, -1, f"clone failed {r.stderr[-300:]}"
    os.makedirs( tmp, exist_ok=True ); done = 0; errs = []
    base_env = dict( os.environ, TMPDIR=tmp + "/" ); base_env.pop( "RIPWIRE_GIVEN_FEATURES", None ); base_env["RIPWIRE_GIVEN_LEARNED"] = os.environ.get( "DUMP_GIVEN_LEARNED", "0" )   # 1: the head is the shipped table's (binary-vs-replay check)
    for iid in todo:
        rb = row_by[iid]; bc = rb["base_commit"]
        co = sh( [ "git", "-c", "gc.auto=0", "checkout", "-q", "-f", bc ], cwd=dst ); sh( [ "git", "-c", "gc.auto=0", "clean", "-qfdx" ], cwd=dst )
        if co.returncode != 0 or sh( [ "git", "rev-parse", "HEAD" ], cwd=dst ).stdout.strip() != bc:
            errs.append( f"{iid}: checkout failed" ); continue
        ib = os.path.join( wd, "idx_" + iid.replace( "/", "__" ) ); blob = ib + ".rich.ripwirecache"
        t0 = time.perf_counter(); r = sh( [ BIN, dst, f"--index-out={ib}", "--top-k=1", "--no-cache" ], env=base_env ); tidx = time.perf_counter() - t0
        if r.returncode != 0 or not os.path.exists( blob ): errs.append( f"{iid}: index failed rc={r.returncode}" ); continue
        keepf = { g.split( ":", 1 )[0] for g in gold_fns( iid ) }
        try:
            q = query_full( iid )
            P, tw = run_for( dst, blob, q, base_env )
            res = dict( plain=[ [ n ] + list( r ) for n, r in enumerate( P ) if n < 300 or r[0] in keepf ], nplain=len( P ), U=top10( P ),
                        anchors=[], wall=dict( index=tidx, plain=tw ) )
            for n, ( a, kinds ) in enumerate( anchors( iid, P ).items() ):
                ff = FEAT + iid.replace( "/", "__" ) + f"__{n}.tsv"
                if os.path.exists( ff ): os.unlink( ff )   # an interrupted attempt's dump must not be credited to this call
                env = dict( base_env, RIPWIRE_GIVEN_FEATURES=ff )
                rg, tg = run_for( dst, blob, q, env, given=sel_of( *a ), topk="60" )
                res["anchors"].append( dict( path=a[0], canon=a[1], sel=sel_of( *a ), kinds=kinds, feat=os.path.basename( ff ) if os.path.exists( ff ) else None,
                                             cfor_top=[ list( r ) for r in rg ], wall=tg ) )
        except Exception as e:
            errs.append( f"{iid}: {e}" ); continue
        finally:
            for leftover in ( blob, ib + ".lean.ripwirecache" ):   # --index-out writes both; the calls read only the rich one
                if os.path.exists( leftover ): os.unlink( leftover )
        tmpf = OUT + "." + iid + ".tmp"; json.dump( res, open( tmpf, "w" ) ); os.replace( tmpf, OUT + iid + ".json" ); done += 1
    shutil.rmtree( dst, ignore_errors=True )
    shutil.rmtree( tmp, ignore_errors=True )   # the binary's TMPDIR auto-caches (qchurn blobs): ~25 MB an instance, never reused across repos
    return repo, done, "; ".join( errs )
by_repo = collections.defaultdict( list )
for i in ids: by_repo[row_by[i]["repo"]].append( i )
order = sorted( by_repo, key=lambda r: ( -len( by_repo[r] ), r ) ); t0 = time.time()
print( f"# {len( ids )} instances (>= 2 gold fns), {len( order )} repos, {JOBS} workers, free {free_gb():.1f} GiB, bin {BIN}", file=sys.stderr, flush=True )
Qr = queue.Queue()
for r in order: Qr.put( r )
fails = []; repo_fails = []; lock = threading.Lock()
def worker( w ):
    while True:
        try: r = Qr.get_nowait()
        except queue.Empty: return
        try:
            repo, done, err = do_repo( ( r, by_repo[r], w ) )
        except Exception as e:                # e.g. a checkout timeout before the per-instance try: the repo did not finish
            repo, done, err = r, -1, f"worker raised {e!r}"[:600]
        print( f"# [{repo}] {done} done {'FAIL ' + err[:300] if err else ''} ({time.time() - t0:.0f}s)", file=sys.stderr, flush=True )
        if err:
            with lock: fails.append( ( repo, err ) )
            if done < 0:
                with lock: repo_fails.append( repo )
th = [ threading.Thread( target=worker, args=( w, ) ) for w in range( JOBS ) ]
for t in th: t.start()
for t in th: t.join()
shutil.rmtree( SCR, ignore_errors=True )
try: os.rmdir( H + "_scratch" )
except OSError: pass
print( f"# finished in {time.time() - t0:.0f}s; {len( fails )} repos with failures", file=sys.stderr )
for r, e in fails: print( f"#   {r}: {e[:600]}", file=sys.stderr )
if repo_fails:   # a repo that never finished (clone failure, a raised worker): the dump is partial; completed instance files stay for a retry
    sys.exit( f"given_dump_run.py: {len( repo_fails )} repo(s) did not finish; rerun to resume" )
