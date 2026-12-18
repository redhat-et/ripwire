#!/usr/bin/env python3
# ml_dump.py — stage 4: per mined pair, a shallow checkout at its base commit, gold from ripwire's own spans (spangold.py), and the
# binary's own feature dumps at the two query lengths, then the checkout is deleted.
#   ml_dump.py WORKER NWORKERS --langs=java,ts,... --bin=STAGE2_BIN --given-bin=GIVEN_BIN [--max-dl-gb=58] [--pause-gib=14] [--stop-gib=12]
# Repos (every repo with ok pairs in the listed languages, sorted by (lang, repo)) are claimed by whichever worker reaches them first
# (work/claims/, exclusive create); a repo's pairs run
# oldest merge first, in ONE git dir, so each later depth-1 fetch downloads only what changed. Per pair:
#   1. checkout: `git fetch --depth 1 origin <base>`; the PR's code patch (its non-test code-file blocks) must `git apply --check` there.
#      If it does not, the merge commit's first parent is tried (fetch --depth 2); neither -> skip:patch does not apply at base.
#   2. index: STAGE2_BIN --index-out=<tmp>/<iid> --no-cache (blob <iid>.rich.ripwirecache: the LTR dump's file key uses that basename).
#   3. gold: apply the code patch, `git diff -U0` against base gives the exact changed base lines, restore (git status must be clean);
#      those lines -> the OUTERMOST fn/method span of ripwire's index (spangold.gold_functions). Test files and added files are never gold.
#      0 gold functions -> skip:no edited function; > 20 -> skip:> 20 edited functions.
#   4. dumps, for q1200 (the training canon: run_locbench.py's whitespace-collapsed prefix) and qfull (the full issue, the evaluated query):
#        A  RIPWIRE_LTR=0 RIPWIRE_STAGE2=0, RIPWIRE_LTR_FEATURES=<feat>/ltr_<tag>/   --for=q --top-k=200 --format=candidates   (pipeline.py dump ltr)
#        B  RIPWIRE_STAGE2=0                                                          the same 200 rows (stage 2's "off" run for the replay)
#        C  defaults, RIPWIRE_STAGE2_FEATURES=<feat>/s2_<tag>/<iid>.tsv               the same 200 rows (pipeline.py dump stage2)
#        D  defaults, --top-k=1000000000                                              the deep rows (worker.py's _ext.json rows: labels)
#      When the collapsed issue is <= 1,200 characters the two queries are equal: qfull reuses q1200's answers and dump files.
#   5. --given (>= 2 gold functions): GIVEN_BIN (the binary the shipped --given table was trained from) indexes its own blob, answers the
#      plain deep --for on the full issue, picks the P and L anchors exactly as given_dump_run.py does, and dumps
#      RIPWIRE_GIVEN_FEATURES=<feat>/given/<iid>__<n>.tsv with RIPWIRE_GIVEN_LEARNED=0 and --top-k=60.
# Guards: free disk is read before every pair: below PAUSE_GIB the worker waits, below STOP_GIB it stops. The checkout download (growth of
# .git per fetch, summed over every worker's download_w*.json) stops a worker before it passes MAX_DL_GB. Resumable: a pair with a
# dump/<iid>.json (ok or skip) is not run again.
import os, sys, json, time, shutil, glob, gzip, collections, xml.etree.ElementTree as ET
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M
import spangold as SG
sh = SG.sh

TOPK_DEEP = "1000000000"
MAX_GOLD = 20
GTITLED = False   # the --given binary's title rule (main() probes it; M.TITLED is the --bin binary's)

def free_gib(): return shutil.disk_usage( "/" ).free / 2**30
def du_bytes( p ):
    r = sh( [ "du", "-sk", p ] ); return int( r.stdout.split()[0] ) * 1024 if r.returncode == 0 and r.stdout.strip() else 0

def code_patch( diff ):
    """the diff's blocks for non-test code files (ml_common.is_code_file on either side), joined; -> (patch text, [paths])"""
    blocks, cur = [], None
    for line in diff.splitlines( keepends=True ):
        m = SG.DIFF_HDR_RE.match( line.rstrip( "\n" ) )
        if m:
            cur = [ m.group( 1 ), m.group( 2 ), [ line ] ]; blocks.append( cur ); continue
        if cur is not None: cur[2].append( line )
    keep = [ b for b in blocks if M.is_code_file( b[0] ) or M.is_code_file( b[1] ) ]
    txt = "".join( "".join( b[2] ) for b in keep )
    if txt and not txt.endswith( "\n" ): txt += "\n"
    return txt, sorted( { b[0] for b in keep } | { b[1] for b in keep } )

def git( wdir, *a, timeout=1800 ): return sh( [ "git", "-c", "gc.auto=0" ] + list( a ), cwd=wdir, timeout=timeout )

def fetch( wdir, sha, depth ):
    b0 = du_bytes( wdir + "/.git" )
    f = git( wdir, "fetch", "-q", "--depth", str( depth ), "origin", sha )
    return f.returncode == 0, max( 0, du_bytes( wdir + "/.git" ) - b0 ), ( f.stderr or "" )[-300:]

def checkout( wdir, rev ):
    co = git( wdir, "checkout", "-q", "-f", rev ); git( wdir, "clean", "-qfdx" )
    return co.returncode == 0

def status( wdir ): return git( wdir, "status", "--porcelain" ).stdout

def clean_tree( wdir, want="" ):
    """restore the checkout; True when `git status` is back to WANT (the status right after checkout: a repo whose index holds CRLF files
    its .gitattributes normalises shows them modified from the start, 12-16 bethington/ghidra-mcp)"""
    git( wdir, "checkout", "-q", "-f", "HEAD", "--", "." ); git( wdir, "clean", "-qfdx" )
    return status( wdir ) == want

def place( wdir, pr, tmp ):
    """-> (base sha used, how, download bytes, error)"""
    patch, _ = code_patch( pr["patch"] )
    pf = os.path.join( tmp, "code.patch" ); open( pf, "w" ).write( patch )
    dl = 0
    ok, b, err = fetch( wdir, pr["base"], 1 ); dl += b
    if ok and checkout( wdir, "FETCH_HEAD" ) and git( wdir, "apply", "--check", pf ).returncode == 0:
        return git( wdir, "rev-parse", "HEAD" ).stdout.strip(), "base", dl, ""
    mc = pr.get( "merge_commit" )
    if not mc: return None, None, dl, "patch does not apply at base (no merge commit)"
    ok2, b, err2 = fetch( wdir, mc, 2 ); dl += b
    if not ok2: return None, None, dl, f"patch does not apply at base; merge commit fetch failed: {err2[-150:]}"
    par = git( wdir, "rev-parse", mc + "^1" ).stdout.strip()
    if par and checkout( wdir, par ) and git( wdir, "apply", "--check", pf ).returncode == 0:
        return par, "merge-parent", dl, ""
    return None, None, dl, "patch does not apply at base or at the merge commit's first parent"

def changed_base_lines( wdir, tmp, paths ):
    """-> (changed_lines of `git diff -U0` over the patched PATHS after applying the code patch, untracked files) or None when the patch
    does not apply; a string (the skip reason) when a patched path was already modified at checkout (its diff would not be the PR's)"""
    pf = os.path.join( tmp, "code.patch" )
    s0 = status( wdir )
    pre = { l[3:] for l in s0.splitlines() if len( l ) > 3 }
    if pre & set( paths ): return "base tree not clean in a patched file (line-ending normalisation)"
    if git( wdir, "apply", pf ).returncode != 0: return None
    d = git( wdir, "diff", "-U0", "--no-color", "--no-ext-diff", "--no-renames", "--", *paths ).stdout
    a = git( wdir, "ls-files", "--others", "--exclude-standard" ).stdout.split()   # added files never reach gold: they are untracked
    if not clean_tree( wdir, s0 ): raise RuntimeError( "could not restore the base tree after the gold diff" )
    return SG.changed_lines( d ), a

def dump_atomic( obj, path ):
    """json to PATH through a same-directory rename, so a reader never sees a half-written file"""
    json.dump( obj, open( path + ".tmp", "w" ) ); os.replace( path + ".tmp", path )

def drop_tmp_cache( env ):
    """the binary's own TMPDIR cache (warm snapshots, ~0.9 GB a call on a large repo): every call here names its index with --cache, so
    nothing in it is reused; deleting it after each call bounds the scratch to one call's worth (12-16: 10 GB piled up in one repo)"""
    t = ( env or {} ).get( "TMPDIR" )
    if t: shutil.rmtree( os.path.join( t, "ripwire" ), ignore_errors=True )

def run_for( binp, wdir, blob, q, env, topk, extra=(), keep=None ):
    """-> (rows, the root's attributes, wall); with KEEP (ext_keep's predicate) only the rows it keeps, as (index, row)"""
    args = [ binp, wdir, f"--for={q}", f"--top-k={topk}", "--format=candidates", f"--cache={blob}" ] + list( extra )
    t0 = time.perf_counter(); r = sh( args, env=env, timeout=900 ); w = time.perf_counter() - t0
    drop_tmp_cache( env )
    if r.returncode != 0: raise RuntimeError( f"{os.path.basename( binp )} rc={r.returncode} {r.stderr[-300:]}" )
    return cand_rows( wdir, r.stdout, keep ) + ( w, )

def cand_rows( wdir, xml, keep=None ):
    """--format=candidates XML -> (rows, the root's attributes); with KEEP(index, row), only the (index, row) it keeps. Streamed, each child
    freed once read: a deep --top-k answer over a large repo (406,505 rows a config) peaked a bench/ltr/pooled/redump.py worker past 6 GB
    held whole (2026-12-17)"""
    pp = ET.XMLPullParser( events=( "start", "end" ) ); memo, rows, attrs, depth, n = {}, [], {}, 0, 0
    for i in range( 0, len( xml ), 1 << 22 ):
        pp.feed( xml[i:i + ( 1 << 22 )] )
        for ev, e in pp.read_events():
            if ev == "start":
                depth += 1
                if depth == 1: root, attrs = e, dict( e.attrib )
                continue
            depth -= 1
            if depth != 1: continue
            if e.tag == "cand":
                raw = e.attrib.get( "p", "" )
                if raw not in memo: memo[raw] = SG.relpath( wdir, raw )
                row = ( memo[raw], e.attrib.get( "id", "" ), e.attrib.get( "k", "" ), int( e.attrib.get( "l", "0" ) or 0 ), e.attrib.get( "n", "" ),
                        float( e.attrib.get( "s", "0" ) or 0 ) )
                if keep is None: rows.append( row )
                elif keep( n, row ): rows.append( ( n, row ) )
                n += 1
            root.remove( e )
    pp.close()
    return rows, attrs

def fnv1a64( s ):
    """the LTR dump's file key (bench/ltr/build_dataset.py fnv): fnv1a64 over the UTF-8 of task + NUL + the cache file's basename"""
    h = 0xcbf29ce484222325
    for b in s.encode(): h = ( ( h ^ b ) * 0x100000001b3 ) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h

LANG_OF_EXT = { "java": "java", "ts": "ts", "tsx": "ts", "mts": "ts", "cts": "ts", "js": "js", "jsx": "js", "mjs": "js", "cjs": "js", "go": "go",
                "rs": "rust", "c": "c", "h": "c/cpp", "cc": "cpp", "cpp": "cpp", "cxx": "cpp", "hpp": "cpp", "hh": "cpp", "hxx": "cpp", "ipp": "cpp",
                "tpp": "cpp", "inl": "cpp", "cu": "cuda", "cuh": "cuda", "m": "objc", "mm": "objcpp", "cs": "csharp", "rb": "ruby", "py": "python",
                "swift": "swift", "sh": "bash", "bash": "bash", "json": "json", "metal": "metal" }
FACTS_COLS = ( "path", "lang", "bytes", "n_defs", "n_fn", "n_defs_name_elsewhere", "top_dir", "dir_key" )

def write_facts( rows, wdir, out ):
    """one row per file of ripwire's deep candidates list (every indexed file with >= 1 symbol row; a file the index holds with no symbol
    has no row): its language by extension, size on disk at this checkout, definition rows (every candidate row: fn, method, cls, data,
    ...), fn/method rows, how many of its definition rows have a NAME also defined in another file, the first path component, and the
    directory (the package key: a Go package, a Java package path, a Rust/C module directory)"""
    by, files_of = collections.defaultdict( list ), collections.defaultdict( set )
    for x in rows:
        by[x[0]].append( x ); files_of[x[4]].add( x[0] )
    lines = [ "\t".join( FACTS_COLS ) ]
    for path in sorted( by ):
        try: size = os.path.getsize( os.path.join( wdir, path ) )
        except OSError: size = -1
        rs = by[path]
        lines.append( "\t".join( str( v ) for v in ( path, LANG_OF_EXT.get( M.ext_of( path ), M.ext_of( path ) or "-" ), size, len( rs ),
                      sum( 1 for x in rs if x[2] in SG.FNK ), sum( 1 for x in rs if len( files_of[x[4]] ) > 1 ),
                      path.split( "/", 1 )[0] if "/" in path else ".", os.path.dirname( path ) or "." ) ) )
    with open( out + ".tmp", "wb" ) as raw, gzip.GzipFile( filename="", mode="wb", compresslevel=9, fileobj=raw, mtime=0 ) as fh:   # mtime 0: same bytes every run
        fh.write( ( "\n".join( lines ) + "\n" ).encode() )
    os.replace( out + ".tmp", out )

def gzip_file( p ):
    """p -> p.gz (level 6, mtime 0 so the bytes do not depend on when), p removed: an LTR dump repeats the task text on every row, ~15x smaller gzipped (12-16: 1.7 MB a pair raw)"""
    with open( p, "rb" ) as fi, open( p + ".gz.tmp", "wb" ) as raw, gzip.GzipFile( filename="", mode="wb", compresslevel=6, fileobj=raw, mtime=0 ) as fo:
        shutil.copyfileobj( fi, fo )
    os.replace( p + ".gz.tmp", p + ".gz" ); os.unlink( p )

def short( rows ): return [ [ r[0], r[1], r[2], r[3] ] for r in rows ]

def ext_keep( gold_files ):
    """worker.py's _ext row rule as a predicate over rows in answer order: the first 300, then any row in a top-50 file or a gold file.
    keep.n counts the rows seen"""
    keepf = set( gold_files )
    def keep( i, r ):
        keep.n = i + 1
        if i < 50: keepf.add( r[0] )
        return i < 300 or r[0] in keepf
    keep.n = 0
    return keep

def ext_row( i, r ): return [ i, r[0], r[4], r[1], r[2], r[5], r[3] ]

def ext_rows( rows, gold_files ):
    keep = ext_keep( gold_files )
    return [ ext_row( i, r ) for i, r in enumerate( rows ) if keep( i, r ) ]   # worker.py's _ext rows

def given_anchors( rows, G ):
    """given_dump_run.py anchors(): P = best gold fn row in the plain answer's top-10 files when >= 2 gold fns sit there; L = best gold fn
    row in the first 300"""
    U = []
    for r in rows[:50]:
        if r[0] not in U: U.append( r[0] )
    U = U[:10]; out = collections.OrderedDict()
    key = lambda r: r[0] + ":" + SG.qual( r[0], r[1].split( "::" )[-1], r[1] )
    if sum( 1 for g in G if g.split( ":", 1 )[0] in U ) >= 2:
        a = next( ( r for r in rows if r[2] in SG.FNK and r[0] in U and key( r ) in G ), None )
        if a is not None: out.setdefault( ( a[0], a[1] ), [] ).append( "P" )
    a = next( ( r for r in rows[:300] if r[2] in SG.FNK and key( r ) in G ), None )
    if a is not None: out.setdefault( ( a[0], a[1] ), [] ).append( "L" )
    return out, U

def sel_of( path, canon ): return canon if canon.startswith( path + "::" ) else f"{path}:{canon}"

def do_pair( pr, wdir, tmp, feat, S2BIN, GBIN ):
    iid = pr["iid"]
    res = dict( iid=iid, lang=pr["lang"], repo=pr["repo"], pr=pr["pr"], issue_number=pr["issue_number"], pr_base=pr["base"],
                merge_commit=pr.get( "merge_commit" ), merged=pr.get( "merged" ) )
    base, how, dl, err = place( wdir, pr, tmp )
    res["download_bytes"] = dl
    if base is None: return dict( res, status="skip:" + err )
    res.update( base_commit=base, base_from=how )
    env0 = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }; env0["TMPDIR"] = tmp + "/"
    ib = os.path.join( tmp, iid ); blob = ib + ".rich.ripwirecache"
    t0 = time.perf_counter(); r = sh( [ S2BIN, wdir, f"--index-out={ib}", "--top-k=1", "--no-cache" ], env=env0 ); tidx = time.perf_counter() - t0
    drop_tmp_cache( env0 )
    if os.path.exists( ib + ".lean.ripwirecache" ): os.unlink( ib + ".lean.ripwirecache" )
    if r.returncode != 0 or not os.path.exists( blob ): return dict( res, status=f"skip:index failed rc={r.returncode}" )
    res["wall"] = dict( index=round( tidx, 3 ) )
    got = changed_base_lines( wdir, tmp, code_patch( pr["patch"] )[1] )
    if got is None: return dict( res, status="skip:patch apply failed after check" )
    if isinstance( got, str ): return dict( res, status="skip:" + got )
    ch, added = got
    ps = M.problem_statement( pr["title"], pr["body"] )
    qf = M.query_of( ps, 10**9 ); q12 = M.query_of( ps, 1200 )
    res.update( ps_chars=len( ps.strip() ), q_chars=len( qf ), same_query=( qf == q12 ) )
    rowsD, attD, w = run_for( S2BIN, wdir, blob, qf, env0, TOPK_DEEP ); res["wall"]["deep_full"] = round( w, 3 )
    ff = os.path.join( os.path.dirname( feat ), "facts", pr["repo"].replace( "/", "__" ) + ".tsv.gz" )
    if not os.path.exists( ff ):            # per repo, at the first of its pairs that reaches the deep run (the lock records which)
        write_facts( rowsD, wdir, ff ); res["facts_written"] = os.path.basename( ff )
    universe = { x[0] for x in rowsD }
    gold_files = sorted( p for p, c in ch.items() if not c["added"] and p in universe and not M.is_test_file( p ) and p not in added )
    gold, gstat, spans = SG.gold_functions( S2BIN, wdir, blob, [ x[:5] for x in rowsD ], gold_files, ch, env0 )
    drop_tmp_cache( env0 )
    gold_keys = []
    names = { ( x[0], x[1] ): x[4] for x in rowsD }
    for p, cid in gold:
        k = p + ":" + SG.qual( p, names.get( ( p, cid ), cid.split( "::" )[-1] ), cid )
        if k not in gold_keys: gold_keys.append( k )
    res.update( gold=[ list( g ) for g in gold ], gold_spans=[ list( g ) for g in spans ], edit_functions=gold_keys,
                gold_files=sorted( { g[0] for g in gold } ), changed_files=sorted( ch ), gold_stat=gstat, n_gold=len( spans ), n_gold_keys=len( gold_keys ),
                gold_defs_window="all" )         # absent on dumps written before --defs ran with --limit (they read the 16-row default)
    if gstat.get( "defs_lookup_failed" ): return dict( res, status=f"skip:--defs lookup failed for {gstat['defs_lookup_failed']} selector(s)" )   # gold would be incomplete
    if not spans: return dict( res, status="skip:no edited function" )
    if len( spans ) > MAX_GOLD: return dict( res, status=f"skip:> {MAX_GOLD} edited functions" )
    envA = dict( env0, RIPWIRE_LTR="0", RIPWIRE_STAGE2="0" ); envB = dict( env0, RIPWIRE_STAGE2="0" ); envC = dict( env0 )
    runs = {}
    for tag, q in ( ( "q1200", q12 ), ( "qfull", qf ) ):
        if tag == "qfull" and qf == q12:
            runs["qfull"] = dict( same_as="q1200" )
            s2a = os.path.join( feat, "s2_q1200", iid + ".tsv" )
            if os.path.exists( s2a ): shutil.copyfile( s2a, os.path.join( feat, "s2_qfull", iid + ".tsv" ) )
            for f in runs["q1200"].get( "ltr_files", [] ):
                shutil.copyfile( os.path.join( feat, "ltr_q1200", f + ".gz" ), os.path.join( feat, "ltr_qfull", f + ".gz" ) )
            continue
        ltrdir = os.path.join( feat, "ltr_" + tag ) + "/"; s2f = os.path.join( feat, "s2_" + tag, iid + ".tsv" )
        rA, aA, wA = run_for( S2BIN, wdir, blob, q, dict( envA, RIPWIRE_LTR_FEATURES=ltrdir ), "200" )
        lf = fnv1a64( q + "\0" + os.path.basename( blob ) ) + ".tsv"
        ltr_files = [ lf ] if os.path.exists( ltrdir + lf ) else []
        if ltr_files: gzip_file( ltrdir + lf )        # stored as <key>.tsv.gz (build_dataset.py reads either); ltr_files keeps the key name
        rB, aB, wB = run_for( S2BIN, wdir, blob, q, envB, "200" )
        rC, aC, wC = run_for( S2BIN, wdir, blob, q, dict( envC, RIPWIRE_STAGE2_FEATURES=s2f ), "200" )
        if tag == "qfull": rD, aD, wD = rowsD, attD, res["wall"]["deep_full"]
        else: rD, aD, wD = run_for( S2BIN, wdir, blob, q, envC, TOPK_DEEP )
        runs[tag] = dict( A=short( rA ), B=short( rB ), C=short( rC ), attrs=dict( A=aA, B=aB, C=aC, D=aD ), n_deep=len( rD ),
                          ext=ext_rows( rD, res["gold_files"] ), ltr_files=ltr_files, s2_file=( iid + ".tsv" ) if os.path.exists( s2f ) else None,
                          wall=dict( A=round( wA, 3 ), B=round( wB, 3 ), C=round( wC, 3 ), D=round( wD, 3 ) ) )
    res["runs"] = runs
    if len( gold_keys ) >= 2:
        qg = qf if GTITLED == M.TITLED else M.query_of( ps, 10**9, titled=GTITLED )   # the --given binary's own title rule
        res["given"] = do_given( wdir, tmp, feat, GBIN, iid, qg, set( gold_keys ), res["gold_files"], env0 )
    if os.path.exists( blob ): os.unlink( blob )
    return dict( res, status="ok" )

def do_given( wdir, tmp, feat, GBIN, iid, q, G, gold_files, env0 ):
    env = dict( env0, RIPWIRE_GIVEN_LEARNED="0" )
    ib = os.path.join( tmp, iid + ".given" ); blob = ib + ".rich.ripwirecache"
    t0 = time.perf_counter(); r = sh( [ GBIN, wdir, f"--index-out={ib}", "--top-k=1", "--no-cache" ], env=env ); tidx = time.perf_counter() - t0
    drop_tmp_cache( env )
    if os.path.exists( ib + ".lean.ripwirecache" ): os.unlink( ib + ".lean.ripwirecache" )
    if r.returncode != 0 or not os.path.exists( blob ): return dict( error=f"given index failed rc={r.returncode}" )
    try:
        P, _, tw = run_for( GBIN, wdir, blob, q, env, TOPK_DEEP )
        keepf = set( gold_files )
        anc, U = given_anchors( P, G )
        out = dict( plain=[ [ n ] + list( x[:5] ) for n, x in enumerate( P ) if n < 300 or x[0] in keepf ], nplain=len( P ), U=U, anchors=[],
                    wall=dict( index=round( tidx, 3 ), plain=round( tw, 3 ) ) )
        for n, ( a, kinds ) in enumerate( anc.items() ):
            ff = os.path.join( feat, "given", f"{iid}__{n}.tsv" )
            rg, _, tg = run_for( GBIN, wdir, blob, q, dict( env, RIPWIRE_GIVEN_FEATURES=ff ), "60", extra=( f"--given={sel_of( *a )}", ) )
            out["anchors"].append( dict( path=a[0], canon=a[1], sel=sel_of( *a ), kinds=kinds, feat=os.path.basename( ff ) if os.path.exists( ff ) else None,
                                         cfor_top=[ list( x[:5] ) for x in rg ], wall=round( tg, 3 ) ) )
        return out
    except Exception as e:
        return dict( error=repr( e )[:400] )
    finally:
        if os.path.exists( blob ): os.unlink( blob )

def claim( lang, repo, cd=None ):
    """take a repo for this process: <cd>/<lang>__<owner>__<name> (cd defaults to work/claims) is created exclusively and holds the pid;
    a claim whose pid is no longer alive (a stopped earlier run) is taken over"""
    cd = cd or os.path.join( M.ROOT, "work", "claims" ); os.makedirs( cd, exist_ok=True )
    f = os.path.join( cd, f"{lang}__{repo.replace( '/', '__' )}" )
    for _ in range( 2 ):
        tmpf = f"{f}.{os.getpid()}.tmp"                  # the pid is written first, then linked in place: a claim is never seen empty
        with open( tmpf, "w" ) as fh: fh.write( str( os.getpid() ) )
        try:
            os.link( tmpf, f ); return True
        except FileExistsError:
            try: pid = int( open( f ).read().strip() or 0 )
            except ( OSError, ValueError ): pid = 0
            if pid == os.getpid(): return True
            if pid <= 0: pid = 2**31     # an empty or garbled claim is stale (kill( 0 ) would signal our own group)
            try:
                os.kill( pid, 0 ); return False            # alive: another worker has it
            except PermissionError:
                return False                               # alive under another user: not ours to take
            except ( ProcessLookupError, OverflowError, ValueError ):
                try: os.unlink( f )                        # stale: retry once
                except FileNotFoundError: pass
        finally:
            try: os.unlink( tmpf )
            except FileNotFoundError: pass
    return False

def main():
    wi, nw = int( sys.argv[1] ), int( sys.argv[2] )
    o, _ = M.C.opts( sys.argv[3:] )
    langs = o["langs"].split( "," ); S2BIN, GBIN = os.path.abspath( o["bin"] ), os.path.abspath( o["given-bin"] )
    global GTITLED
    M.TITLED, GTITLED = M.title_rule( S2BIN ), M.title_rule( GBIN )   # title + newline + body only for a binary that states the rule
    max_dl = float( o.get( "max-dl-gb", "58" ) ) * 1e9; pause, stop = float( o.get( "pause-gib", "14" ) ), float( o.get( "stop-gib", "12" ) )
    WORK = os.path.join( M.ROOT, "work", f"w{wi}" ); os.makedirs( WORK, exist_ok=True )
    logf = open( os.path.join( M.ROOT, "logs", f"dump_w{wi}.log" ), "a" )
    def say( s ): print( time.strftime( "%F %T " ) + s, file=logf, flush=True )
    jobs = []
    for lang in langs:
        d = M.lang_dir( lang )
        for sub in ( "dump", "facts", "feat/ltr_q1200", "feat/ltr_qfull", "feat/s2_q1200", "feat/s2_qfull", "feat/given" ):
            os.makedirs( os.path.join( d, sub ), exist_ok=True )
        by = collections.defaultdict( list )
        for r in M.jsonl( os.path.join( d, "pairs.jsonl" ) ):
            if r["status"] == "ok": by[r["repo"]].append( r )
        for repo in sorted( by ): jobs.append( ( lang, repo, sorted( by[repo], key=lambda r: ( r.get( "merged" ) or "", int( r["pr"] ) ) ) ) )
    mine = jobs   # every worker walks every job and takes a repo only by claiming it (claim()): no worker idles while another has a queue
    dlf = os.path.join( M.ROOT, "work", f"download_w{wi}.json" )
    dl = json.load( open( dlf ) ) if os.path.exists( dlf ) else {}
    peakf = os.path.join( M.ROOT, "work", f"disk_w{wi}.json" )
    peak = json.load( open( peakf ) ) if os.path.exists( peakf ) else dict( min_free_gib=1e9, max_work_bytes=0 )
    say( f"title rule: --bin {M.TITLED}, --given-bin {GTITLED}" )
    say( f"worker {wi}/{nw}: {len( mine )} repos, {sum( len( j[2] ) for j in mine )} pairs; free {free_gib():.1f} GiB" )
    for lang, repo, prs in mine:
        d = M.lang_dir( lang ); feat = os.path.join( d, "feat" )
        todo = [ p for p in prs if not os.path.exists( os.path.join( d, "dump", p["iid"] + ".json" ) ) ]
        if not todo or not claim( lang, repo ): continue
        wdir = os.path.join( WORK, repo.replace( "/", "__" ) ); tmp = os.path.join( WORK, "tmp" )
        os.makedirs( tmp, exist_ok=True )
        if not os.path.exists( wdir + "/.git" ):
            os.makedirs( wdir, exist_ok=True )
            git( wdir, "init", "-q" ); git( wdir, "remote", "add", "origin", f"https://github.com/{repo}.git" )
        for pr in todo:
            while True:
                fg = free_gib()
                if fg < stop: say( f"STOP: {fg:.1f} GiB free < {stop}" ); shutil.rmtree( wdir, ignore_errors=True ); clear_dir( tmp ); return
                if fg >= pause: break
                say( f"PAUSE: {fg:.1f} GiB free < {pause}" ); time.sleep( 120 )
            tot = sum( sum( json.load( open( f ) ).values() ) for f in glob.glob( os.path.join( M.ROOT, "work", "download_w*.json" ) ) if f != dlf ) + sum( dl.values() )
            if tot > max_dl:
                say( f"STOP: checkout downloads {tot / 1e9:.2f} GB > {max_dl / 1e9:.0f} GB" ); shutil.rmtree( wdir, ignore_errors=True ); clear_dir( tmp ); return
            t0 = time.time()
            try:
                res = do_pair( pr, wdir, tmp, feat, S2BIN, GBIN )
            except Exception as e:
                res = dict( iid=pr["iid"], lang=lang, repo=repo, pr=pr["pr"], status=f"fail:{e!r}"[:500] )
                clean_tree( wdir ) if os.path.exists( wdir + "/.git" ) else None
            dl[pr["iid"]] = res.get( "download_bytes", 0 ); dump_atomic( dl, dlf )   # the other worker reads it (12-17: a torn read killed one)
            wb = du_bytes( WORK ); fg = free_gib()
            peak["min_free_gib"] = min( peak["min_free_gib"], round( fg, 2 ) ); peak["max_work_bytes"] = max( peak["max_work_bytes"], wb )
            dump_atomic( peak, peakf )
            clear_dir( tmp )                               # per-pair scratch (index blobs on a skip or failure, TMPDIR caches) never outlives its pair
            res["wall_total"] = round( time.time() - t0, 1 )
            out = os.path.join( d, "dump", pr["iid"] + ".json" )
            if not res["status"].startswith( "fail" ):
                dump_atomic( res, out )
            say( f"{lang} {pr['iid']}: {res['status'][:120]} gold={res.get( 'n_gold' )} given={'given' in res} {res['wall_total']}s "
                 f"dl={res.get( 'download_bytes', 0 ) / 2**20:.1f}MiB work={wb / 2**20:.0f}MiB free={fg:.1f}GiB tot_dl={( tot + res.get( 'download_bytes', 0 ) ) / 1e9:.2f}GB" )
        shutil.rmtree( wdir, ignore_errors=True )
        clear_dir( tmp )
    say( "worker done" )

def clear_dir( d ):
    """empty a scratch directory (keep the directory)"""
    if not os.path.isdir( d ): return
    for f in os.listdir( d ):
        p = os.path.join( d, f ); shutil.rmtree( p, ignore_errors=True ) if os.path.isdir( p ) else os.unlink( p )

if __name__ == "__main__":
    main()
