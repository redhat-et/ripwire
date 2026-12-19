#!/usr/bin/env python3
# run_nonpy.py — Task 1: non-Python no-harm screen for the learned --for passes (LTR first-pass rerank, stage 2) and learned --given.
# Per sampled Multi-SWE-bench instance (sample.json from mine.py), on ONE shallow checkout at base.sha and ONE index blob (built by
# stage2_explain_939 with --index-out --no-cache; all three binaries read it without rewriting it — checked on fmt, see NONPY_NOHARM.md):
#   A  stage2_explain_939  RIPWIRE_LTR=0 RIPWIRE_STAGE2=0     --for=<full issue text> --format=candidates --top-k=1e9
#   B  stage2_explain_939  RIPWIRE_STAGE2=0                   (LTR only)
#   C  stage2_explain_939  (defaults: LTR + stage 2)
#   X  stage2_explain_939  default XML + --explain-rank      (did stage 2 run / why not; did the LTR pass move rows)
#   D  given_c1            --for=<issue> --given=<anchor>     anchor = the best-ranked gold function of arm C (multi-function issues)
#   E  given_learned_wip   same (learned --given table on by default)
# Gold functions: every non-added gold file's changed base lines (removed lines; for a pure insertion, the base lines either side of
# it) mapped to the OUTERMOST fn/method span of ripwire's own index that contains them (start line from the candidates export l=,
# end line from --defs=<path:name> e=). An insertion between two functions maps to none (added functions are never gold).
# Checkouts: one git dir per repo (instances of a repo run back to back), `git fetch --depth 1 origin <sha>`; the dir is deleted when
# the repo's instances are done. Download bytes = growth of .git per fetch. Disk guard: stop below MIN_FREE_GIB.
#   run_nonpy.py <worker-index> <n-workers>
import json, os, re, shutil, subprocess, sys, time, hashlib, collections, xml.etree.ElementTree as ET
H = os.path.join( os.environ.get( "LEARNED_MULTISWE" ) or os.path.join( os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) ), "multiswe" ), "" )   # sample.json in (mine_multiswe.py), out/ and work/ under it
BIN = os.path.join( os.environ.get( "LEARNED_BINDIR", "bin" ), "" )   # the binaries the arms name (stage2_explain_939, given_c1, given_learned_wip)
S2, GH, GL = BIN + "stage2_explain_939", BIN + "given_c1", BIN + "given_learned_wip"
OUT = H + "out/"; WORK = H + "work/"
MIN_FREE_GIB = 14.0
FNK = { "fn", "method" }
os.makedirs( OUT, exist_ok=True )

def free_gib():   # the filesystem that receives checkouts and indexes (WORK, or its nearest existing parent), not "/"
    p = os.path.abspath( WORK )
    while not os.path.exists( p ) and os.path.dirname( p ) != p: p = os.path.dirname( p )
    return shutil.disk_usage( p ).free / 2**30
def sh( args, cwd=None, env=None, timeout=3600 ):
    return subprocess.run( args, cwd=cwd, env=env, capture_output=True, text=True, timeout=timeout )
def du_bytes( p ):
    r = sh( [ "du", "-sk", p ] ); return int( r.stdout.split()[0] ) * 1024 if r.returncode == 0 and r.stdout else 0

def relpath( repo, raw ):
    base = os.path.realpath( repo )
    real = os.path.realpath( raw if os.path.isabs( raw ) else os.path.join( base, raw ) )
    p = os.path.relpath( real, base ).replace( os.sep, "/" )
    return raw.replace( os.sep, "/" ) if p == ".." or p.startswith( "../" ) else p

def parse_cands( xml, repo ):
    root = ET.fromstring( xml )
    rows, memo = [], {}
    for c in root.findall( "cand" ):
        raw = c.attrib.get( "p", "" )
        if raw not in memo: memo[raw] = relpath( repo, raw )
        rows.append( ( memo[raw], c.attrib.get( "id", "" ), c.attrib.get( "k", "" ), int( c.attrib.get( "l", "0" ) or 0 ), c.attrib.get( "n", "" ) ) )
    return rows, dict( root.attrib )

def run_for( binp, repo, blob, q, env, extra=() ):
    args = [ binp, repo, f"--for={q}", "--top-k=1000000000", "--format=candidates", f"--cache={blob}" ] + list( extra )
    t0 = time.perf_counter(); r = sh( args, env=env ); w = time.perf_counter() - t0
    if r.returncode != 0: raise RuntimeError( f"{os.path.basename( binp )} rc={r.returncode} {r.stderr[-300:]}" )
    rows, attrs = parse_cands( r.stdout, repo )
    return rows, attrs, w

# ---- patch → changed base lines per file -------------------------------------------------------------------------------------------
HUNK_RE = re.compile( r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@' )
DIFF_HDR_RE = re.compile( r'^diff --git a/(.+) b/(.+)$' )
def changed_lines( patch ):
    # file -> dict(removed=set(base lines), ins=[(before, after)] base lines bracketing each pure insertion run, added=bool)
    out, cur, base = {}, None, None
    pending_ins = False
    for line in patch.splitlines():
        m = DIFF_HDR_RE.match( line )
        if m:
            cur = out.setdefault( m.group( 1 ), dict( removed=set(), ins=[], added=False ) ); base = None; continue
        if cur is None: continue
        if line.startswith( "new file mode" ): cur["added"] = True; continue
        h = HUNK_RE.match( line )
        if h:
            base = int( h.group( 1 ) ); cnt = h.group( 2 )
            if cnt == "0": base += 1            # "-N,0": the insertion goes after base line N
            continue
        if base is None or line.startswith( "\\" ): continue
        c = line[:1]
        if c == "-": cur["removed"].add( base ); base += 1
        elif c == "+":
            if not cur["ins"] or cur["ins"][-1] != ( base - 1, base ): cur["ins"].append( ( base - 1, base ) )
        else: base += 1
    return out

def defs_spans( binp, repo, blob, path, names ):
    # --defs=<path:name> (16 selectors per call): every definition row of those names IN this file, as (start, end, name);
    # rows without e= (ripwire's extent_suspect / unknown extent) come back as (start, None, name)
    out = set()
    names = sorted( set( names ) )
    for i in range( 0, len( names ), 16 ):
        chunk = names[i:i + 16]
        r = sh( [ binp, repo, "--defs=" + ",".join( f"{path}:{n}" for n in chunk ), f"--cache={blob}", "--def-sigs=off" ] )
        if r.returncode == 0: out |= parse_defs( r.stdout, repo, path ); continue
        for n in chunk:                 # one by one, so one unparseable selector does not lose the batch
            r1 = sh( [ binp, repo, f"--defs={path}:{n}", f"--cache={blob}", "--def-sigs=off" ] )
            if r1.returncode == 0: out |= parse_defs( r1.stdout, repo, path )
    return out

D_RE = re.compile( r'<d\b([^>]*)/?>' )
A_RE = re.compile( r'(\w+)="([^"]*)"' )
def unesc( x ): return x.replace( "&lt;", "<" ).replace( "&gt;", ">" ).replace( "&quot;", '"' ).replace( "&apos;", "'" ).replace( "&amp;", "&" )
def parse_defs( xml, repo, path ):
    out = set()
    for m in D_RE.finditer( xml ):
        a = dict( A_RE.findall( m.group( 1 ) ) )
        p = unesc( a.get( "p", "" ) ); e = a.get( "e" )
        if ":" not in p or a.get( "t" ) not in FNK: continue
        f, _, ln = p.rpartition( ":" )
        if relpath( repo, f ) != path: continue
        try: out.add( ( int( ln ), int( e ) if e else None, unesc( a.get( "n", "" ) ) ) )
        except ValueError: pass
    return out

def gold_functions( inst, repo, blob, rowsA, gold_files ):
    ch = changed_lines( inst["fix_patch"] )
    by_file = collections.defaultdict( list )          # path -> [(name line, name, id)]
    for p, cid, k, l, n in rowsA:
        if k in FNK and p in gold_files: by_file[p].append( ( l, n, cid ) )
    gold, stat = [], collections.Counter()
    for p in gold_files:
        c = ch.get( p )
        if not c or c["added"]: continue
        if not c["removed"] and not c["ins"]: continue
        cands = by_file[p]
        defs = defs_spans( S2, repo, blob, p, [ n for _, n, _ in cands ] ) if cands else set()
        known, unknown = [], []
        for st, en, n in sorted( defs, key=lambda d: ( d[0], d[1] or 0, d[2] ) ):
            if en is None: unknown.append( st ); continue
            ids = [ ( l, cid ) for l, nn, cid in cands if st <= l <= en and ( nn == n or n.endswith( ( '::' + nn, '.' + nn, '#' + nn ) ) ) ]
            if not ids: stat["def_without_row"] += 1; continue
            known.append( ( st, en, min( ids )[1] ) )
        stat["spans_known"] += len( known ); stat["spans_unknown"] += len( unknown )
        def outer( lo, hi ):
            enc = [ s for s in known if s[0] <= lo and hi <= s[1] ]
            return min( enc, key=lambda s: ( s[0], -s[1], s[2] ) ) if enc else None
        hit = []
        for lo, hi, what in [ ( L, L, "removed" ) for L in sorted( c["removed"] ) ] + [ ( b, a, "insert" ) for b, a in c["ins"] ]:
            o = outer( lo, hi )
            if o: hit.append( o ); stat[what + "_in_fn"] += 1
            elif any( u <= hi for u in unknown ): stat[what + "_unmapped_after_unknown_span"] += 1
            else: stat[what + "_outside_fn"] += 1
        for s in hit:
            key = ( p, s[2] )
            if key not in gold: gold.append( key )
    return gold, dict( stat )

def file_list( rows ):
    out, seen = [], set()
    for r in rows:
        if r[0] not in seen: seen.add( r[0] ); out.append( r[0] )
    return out
def key_list( rows, kinds=None, limit=None ):
    out, seen = [], set()
    for r in rows:
        if kinds is not None and r[2] not in kinds: continue
        k = ( r[0], r[1] )
        if k not in seen:
            seen.add( k ); out.append( k )
            if limit and len( out ) >= limit: break
    return out
def ranks_in( lst, gold, cap=None ):
    pos = {}
    for i, k in enumerate( lst ):
        pos.setdefault( k, i )
    return [ pos.get( g ) for g in gold ]

def sel_of( key ):
    path, canon = key
    return canon if canon.startswith( path + "::" ) else f"{path}:{canon}"

def ensure_checkout( org, repo, sha, wdir ):
    if not os.path.exists( wdir + "/.git" ):
        os.makedirs( wdir, exist_ok=True )
        sh( [ "git", "init", "-q" ], cwd=wdir ); sh( [ "git", "remote", "add", "origin", f"https://github.com/{org}/{repo}.git" ], cwd=wdir )
        sh( [ "git", "config", "gc.auto", "0" ], cwd=wdir )
    b0 = du_bytes( wdir + "/.git" )
    f = sh( [ "git", "fetch", "-q", "--depth", "1", "origin", sha ], cwd=wdir, timeout=1800 )
    if f.returncode != 0: return None, 0, f"fetch failed: {f.stderr[-300:]}"
    dl = max( 0, du_bytes( wdir + "/.git" ) - b0 )
    co = sh( [ "git", "checkout", "-q", "-f", "FETCH_HEAD" ], cwd=wdir )
    sh( [ "git", "clean", "-qfdx" ], cwd=wdir )
    head = sh( [ "git", "rev-parse", "HEAD" ], cwd=wdir ).stdout.strip()
    if co.returncode != 0 or head != sha: return None, dl, f"checkout failed head={head} {co.stderr[-200:]}"
    return wdir, dl, ""

def do_instance( inst, wdir, tmp ):
    iid = inst["instance_id"]
    env0 = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }; env0["TMPDIR"] = tmp + "/"   # no inherited ranking override: each arm sets its own
    envA = dict( env0, RIPWIRE_LTR="0", RIPWIRE_STAGE2="0" ); envB = dict( env0, RIPWIRE_STAGE2="0" ); envC = dict( env0 )
    for k in ( "RIPWIRE_LTR", "RIPWIRE_STAGE2", "RIPWIRE_GIVEN_LEARNED", "RIPWIRE_STAGE2_MODEL", "RIPWIRE_GIVEN_FEATURES" ): envC.pop( k, None )
    envC2 = dict( envC )
    for e in ( envA, envB ): e.pop( "RIPWIRE_GIVEN_LEARNED", None )
    ib = os.path.join( tmp, "idx" ); blob = ib + ".rich.ripwirecache"
    for f in ( blob, ib + ".lean.ripwirecache" ):
        if os.path.exists( f ): os.unlink( f )
    t0 = time.perf_counter()
    r = sh( [ S2, wdir, f"--index-out={ib}", "--no-cache" ], env=envC )
    tidx = time.perf_counter() - t0
    if r.returncode != 0 or not os.path.exists( blob ): raise RuntimeError( f"index failed rc={r.returncode} {r.stderr[-300:]}" )
    if os.path.exists( ib + ".lean.ripwirecache" ): os.unlink( ib + ".lean.ripwirecache" )
    q = inst["query"]
    res = dict( instance_id=iid, lang=inst["lang"], repo=f"{inst['org']}/{inst['repo']}", qlen=len( q ), wall=dict( index=tidx ) )
    rowsA, attA, w = run_for( S2, wdir, blob, q, envA ); res["wall"]["A"] = w
    rowsB, attB, w = run_for( S2, wdir, blob, q, envB ); res["wall"]["B"] = w
    rowsC, attC, w = run_for( S2, wdir, blob, q, envC ); res["wall"]["C"] = w
    res["attrs"] = dict( A=attA, B=attB, C=attC )
    # firing evidence: stage 2 explain block and the LTR note in the default answer's header
    x = sh( [ S2, wdir, f"--for={q}", "--explain-rank", f"--cache={blob}" ], env=envC )
    m = re.search( r'<stage2_explain\b([^>]*)>', x.stdout ); ex = dict( A_RE.findall( m.group( 1 ) ) ) if m else {}
    ml = re.search( r'\[learned rerank: reordered (\d+) of the top (\d+) rows', x.stdout )
    ms = re.search( r'\[stage 2: (\d+) rows changed place', x.stdout )
    res["fire"] = dict( explain=ex, ltr_moved=int( ml.group( 1 ) ) if ml else 0, s2_changed=int( ms.group( 1 ) ) if ms else 0, x_rc=x.returncode,
                        diff_AB=[ r[:2] for r in rowsA[:50] ] != [ r[:2] for r in rowsB[:50] ], diff_BC=[ r[:2] for r in rowsB[:50] ] != [ r[:2] for r in rowsC[:50] ] )
    universe = set( r[0] for r in rowsA )
    gold_files = [ g for g in inst["gold_files"] if g in universe ]
    res["gold_files_all"] = inst["gold_files"]; res["gold_files"] = gold_files
    if not gold_files:
        res["skip"] = "no indexed gold file"; return res
    gold, gstat = gold_functions( inst, wdir, blob, rowsA, gold_files )
    res["gold_fns"] = gold; res["gold_stat"] = gstat
    res["kinds"] = dict( collections.Counter( r[2] for r in rowsA ) )
    for arm, rows in ( ( "A", rowsA ), ( "B", rowsB ), ( "C", rowsC ) ):
        fl = file_list( rows ); kl = key_list( rows, limit=None )
        res[arm] = dict( file_ranks=ranks_in( fl, gold_files ), fn_ranks=ranks_in( kl, gold ),
                         fnrow_ranks=ranks_in( key_list( rows, FNK ), gold ), top10files=fl[:10] )
    res["C_top50"] = [ list( r[:3] ) for r in rowsC[:50] ]
    # --given arms (multi-function issues with a ranked gold function in C)
    if len( gold ) >= 2:
        rC = res["C"]["fn_ranks"]
        ranked = [ ( r, g ) for r, g in zip( rC, gold ) if r is not None ]
        if ranked:
            ar, anchor = min( ranked, key=lambda x: ( x[0], x[1] ) )
            sel = sel_of( anchor ); rem = [ g for g in gold if g != anchor ]
            res["given"] = dict( anchor=list( anchor ), anchor_rankC=ar, sel=sel, remaining=[ list( g ) for g in rem ] )
            for arm, binp, env in ( ( "D", GH, envC ), ( "E", GL, envC2 ) ):
                try:
                    rows, att, w = run_for( binp, wdir, blob, q, env, extra=( f"--given={sel}", ) )
                except RuntimeError as e:
                    res["given"][arm] = dict( error=str( e ) ); continue
                fr = [ ( r[0], r[1] ) for r in rows if r[2] in FNK ]
                led = bool( fr ) and fr[0] == anchor
                order = []; seen = set()
                for k in fr:
                    if k == anchor or k in seen: continue
                    seen.add( k ); order.append( k )
                pos = { k: i for i, k in enumerate( order ) }
                res["given"][arm] = dict( led=led, rem_ranks=[ pos.get( g ) for g in rem ], wall=w,
                                          top10files=file_list( rows )[:10], n_rows=len( rows ) )
    return res

def main():
    wi, nw = int( sys.argv[1] ), int( sys.argv[2] )
    S = json.load( open( H + "sample.json" ) )["sample"]
    insts = [ i for l in sorted( S ) for i in S[l] ]
    if os.environ.get( "ONLY_IDS" ): insts = [ i for i in insts if i["instance_id"] in set( os.environ["ONLY_IDS"].split( "," ) ) ]
    by_repo = collections.defaultdict( list )
    for i in insts: by_repo[( i["org"], i["repo"] )].append( i )
    repos = sorted( by_repo, key=lambda r: ( -len( by_repo[r] ), r ) )
    mine = [ r for n, r in enumerate( repos ) if n % nw == wi ]
    log = open( H + f"run_w{wi}.log", "a" )
    def say( s ): print( time.strftime( "%H:%M:%S " ) + s, file=log, flush=True )
    say( f"worker {wi}/{nw}: {len( mine )} repos, {sum( len( by_repo[r] ) for r in mine )} instances" )
    dl_file = H + f"download_w{wi}.json"
    dl = json.load( open( dl_file ) ) if os.path.exists( dl_file ) else {}
    for org, repo in mine:
        todo = [ i for i in by_repo[( org, repo )] if not os.path.exists( OUT + i["instance_id"] + ".json" ) ]
        if not todo: continue
        wdir = WORK + f"w{wi}/{org}__{repo}"; tmp = WORK + f"w{wi}/tmp"
        os.makedirs( tmp, exist_ok=True )
        for inst in todo:
            fg = free_gib()
            if fg < MIN_FREE_GIB:
                say( f"STOP: {fg:.1f} GiB free < {MIN_FREE_GIB}" ); return
            tot = sum( dl.values() )
            if tot > 2.0 * 2**30:
                say( f"STOP: checkout downloads {tot / 2**30:.2f} GiB, budget reached" ); return
            iid = inst["instance_id"]
            try:
                w, b, err = ensure_checkout( org, repo, inst["base_sha"], wdir )
                dl[iid] = b; json.dump( dl, open( dl_file, "w" ) )
                if w is None:
                    json.dump( dict( instance_id=iid, lang=inst["lang"], repo=f"{org}/{repo}", qlen=len( inst["query"] ), skip=err ), open( OUT + iid + ".json", "w" ) )
                    say( f"{iid}: SKIP {err}" ); continue
                t0 = time.time()
                res = do_instance( inst, w, tmp ); res["download_bytes"] = b
                tf = OUT + "." + iid + ".tmp"; json.dump( res, open( tf, "w" ) ); os.replace( tf, OUT + iid + ".json" )
                say( f"{iid}: ok {time.time() - t0:.0f}s gold_files={len( res.get( 'gold_files', [] ) )} gold_fns={len( res.get( 'gold_fns', [] ) )} "
                     f"given={'given' in res} dl={b / 2**20:.1f}MiB free={fg:.1f}GiB" )
            except Exception as e:
                say( f"{iid}: FAIL {e!r}" )
        shutil.rmtree( wdir, ignore_errors=True )
    say( "worker done" )

if __name__ == "__main__":
    main()
