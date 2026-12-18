#!/usr/bin/env python3
# redump.py — the combined re-dump (2026-12-17). Stage 2 was fitted on the shipped first pass's order. This re-runs every tune and dev-A
# pair under the pooled first pass, so stage 2 can be refit on the order it will see, and so R = 100 with a 50-row stage-2 block can be
# measured against R = 50 with the shipped block. Per pair: a checkout at the pair's base commit, one index blob, and one deep --for per CONFIG:
#   r50h20   RIPWIRE_LTR_MODEL=<R50 table>                          stage 2's shipped block (RIPWIRE_STAGE2 unset: 20 rows + 5 files)
#   r50h50   RIPWIRE_LTR_MODEL=<R50 table>                          RIPWIRE_STAGE2=30,50,5
#   r100h50  RIPWIRE_LTR_MODEL=<R100 table> RIPWIRE_LTR_ROWS=100     RIPWIRE_STAGE2=30,50,5
# each with RIPWIRE_STAGE2_MODEL=<null table> (one leaf of 0 for every row, so the answer is the stage-2-OFF order a replay starts from,
# README "Retrained on full-issue dumps") and RIPWIRE_STAGE2_FEATURES (the block's feature rows), --top-k=1000000000 --format=candidates.
# Some features are relative to the block (body_rel, cover_rel, share, exclusive), so a 50-row dump cannot stand in for the 20-row block:
# each block has its own dump.
#   redump.py WORKER NWORKERS --sets=c,...,lb_tune,lb_devA --bin=BIN --r50=FILE --r100=FILE --null=FILE --out=DIR
#             [--pause-gib=14] [--stop-gib=12] [--max-dl-gb=75] [--max-work-gb=7] [--max-pairs=N] [--check=1] [--allow-devb=lb_devB]
#             [--configs=r50h20,r50h50,r100h50]   (the configs each pair runs; default all three)
# SETS (no dev-B set by default; the mined dev-B sets are read only by the final end-to-end screen, ltr_e2e.py):
#   <lang>                       a mined language (LEARNED_MULTILANG/<lang>): its tune and devA pairs
#   <lang>_r2_tune, <lang>_r2_devA   round 2 (LEARNED_MULTILANG_R2/<set>)
#   py2_tune, py2_devA           Python round 2 (LEARNED_MULTILANG_PY/python_tune, python_devA)
#   lb_tune, lb_devA             Python Loc-Bench tune (pool_data.PY tune: the 2,070 of its ext file) and dev-A (its devA ids)
#   lb_devB                      Loc-Bench dev-B (its devB ids), only with --allow-devb=lb_devB: one pre-registered read, dumped once into
#                                its own --out by the session entitled to it (bench/learned/TRAINING.md, the re-dump section)
# Mined pairs are fetched depth 1 from GitHub at the dump's base commit, and the query must match the dump's (q_chars). Loc-Bench pairs are
# checked out in an APFS copy-on-write clone (cp -cR) of the frozen repo, as eval/worker.py does: nothing is downloaded and the frozen
# repo is only read. Its query is run_locbench.py's, the whole issue whitespace-collapsed (EVAL_QUERY_CHARS=1000000).
# Out: DIR/<set>/<iid>.json.gz {configs: {cfg: {ext: [i, p, name, id, k, s, l] (worker.py's _ext rows: the first 300 and every row of a top-50
# file or a gold file), n_deep, notes}}, wall, download_bytes}, and DIR/<set>/feat/<cfg>/<iid>.tsv.gz. Resumable: a pair with its json is
# not run again. Repos are claimed by whichever worker reaches them first (ml_dump.claim, DIR/work/claims).
# Guards, before every pair: free disk (wait below --pause-gib, stop below --stop-gib), the checkout downloads summed over every worker
# (DIR/work/download_w*.json; stop past --max-dl-gb), and this worker's work dir (a repo larger than --max-work-gb is dropped and logged).
# --check=1 (smoke only): per pair also (a) RIPWIRE_STAGE2=0 at top 200 under each config's first pass must equal the null run's first
# 200, (b) a top-200 run must write the same feature file as the deep one, (c) the shipped first pass with stage 2 off is compared
# with the source's own stage-2-off rows (mined: the dump's run B; Loc-Bench: the old null-table ext rows), and (d) each config's top 50
# must differ from the shipped first pass's (the table file ran: a candidates answer carries no rerank note), and (e) each config's
# answer with the SHIPPED stage-2 table on its block (s2_shipped rows), for redump_parity.py's replay. The result goes in "check".
# The work-size guard reads only mined sets: a Loc-Bench clone is copy-on-write, so du counts blocks it shares with the frozen repo.
import os, sys, json, time, shutil, glob, gzip, collections
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "learned", "multilang" ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
import ml_common as M
import ml_dump as D
import ltr_e2e as E
import pool_data as PD

CONFIGS = ( ( "r50h20", "r50", None ), ( "r50h50", "r50", "30,50,5" ), ( "r100h50", "r100", "30,50,5" ) )
TOPK_DEEP = "1000000000"

def mined_dir( s ):
    """-> (directory, the split id files to read) for a mined set"""
    if s.startswith( "py2_" ):
        return os.path.join( os.environ["LEARNED_MULTILANG_PY"], "python_" + s[4:] ), [ s[4:] ]
    if "_r2_" in s:
        return os.path.join( os.environ["LEARNED_MULTILANG_R2"], s ), [ s.rsplit( "_", 1 )[1] ]
    return M.lang_dir( s ), [ "tune", "devA" ]

ALLOW_DEVB = set()   # --allow-devb: the dev-B sets this run may dump (lb_devB only)

def jobs_of( s ):
    """-> [(repo, [pair dict])]; a pair dict carries iid, repo, base, query (or the dump's q_chars to check it), gold_files, and the
    source's own stage-2-off rows for --check"""
    if "devB" in s and s not in ALLOW_DEVB:
        sys.exit( f"redump.py: {s} is a dev-B set: dev-B is read only by the final end-to-end screen (or by --allow-devb=lb_devB)" )
    by = collections.defaultdict( list )
    if s in ( "lb_tune", "lb_devA", "lb_devB" ):
        cfg = PD.PY["tune" if s == "lb_tune" else "dev"]
        rows = { r["instance_id"]: r for r in json.load( open( cfg["rows"] ) ) }
        ext = json.load( open( cfg["off"] ) )
        ids = sorted( ext ) if s == "lb_tune" else sorted( l.strip() for l in open( cfg["ids"][s[3:]] ) if l.strip() and l.strip() in ext )
        for iid in ids:
            r = rows[iid]
            by[r["repo"]].append( dict( iid=iid, repo=r["repo"], base=r["base_commit"], query=M.query_of( r["problem_statement"], 1000000 ),
                                        gold_files=sorted( set( PD.gold_of( r["edit_functions"] )[1] ) ), off=[ x[3] for x in ext[iid]["rows"][:200] ] ) )
        return [ ( repo, by[repo] ) for repo in sorted( by ) ]
    d, splits = mined_dir( s )
    ids = set()
    for sp in splits:
        ids |= { l.strip() for l in open( os.path.join( d, f"{sp}_ids.txt" ) ) if l.strip() }
    for pr in M.jsonl( os.path.join( d, "pairs.jsonl" ) ):
        if pr["iid"] not in ids: continue
        f = os.path.join( d, "dump", pr["iid"] + ".json" )
        if not os.path.exists( f ): continue
        dump = json.load( open( f ) )
        if dump.get( "status" ) != "ok": continue
        run = dump["runs"]["qfull"]
        run = dump["runs"][run["same_as"]] if "same_as" in run else run
        by[pr["repo"]].append( dict( iid=pr["iid"], repo=pr["repo"], base=dump["base_commit"], merged=pr.get( "merged" ) or "", pr=int( pr["pr"] ),
                                     query=M.query_of( M.problem_statement( pr["title"], pr["body"] ), 10**9 ), q_chars=dump.get( "q_chars" ),
                                     gold_files=dump.get( "gold_files", [] ), off=[ x[1] for x in run["B"] ] ) )
    return [ ( repo, sorted( by[repo], key=lambda p: ( p["merged"], p["pr"] ) ) ) for repo in sorted( by ) ]

def place( s, pair, wdir ):
    """check out PAIR's base in WDIR -> (ok, download bytes, error)"""
    if s.startswith( "lb_" ):
        if not os.path.exists( wdir + "/.git" ):
            src = os.path.join( LB_REPOS[s], pair["repo"].replace( "/", "__" ) )
            if not os.path.exists( src + "/.git" ): return False, 0, f"no frozen repo {src}"
            shutil.rmtree( wdir, ignore_errors=True )
            if D.sh( [ "cp", "-cR", src, wdir ] ).returncode != 0: return False, 0, "cp -cR failed"
        if not D.checkout( wdir, pair["base"] ): return False, 0, "checkout failed"
        head = D.git( wdir, "rev-parse", "HEAD" ).stdout.strip()
        return head == pair["base"], 0, "" if head == pair["base"] else f"HEAD {head} != base"
    if not os.path.exists( wdir + "/.git" ):
        os.makedirs( wdir, exist_ok=True )
        D.git( wdir, "init", "-q" ); D.git( wdir, "remote", "add", "origin", f"https://github.com/{pair['repo']}.git" )
    ok, dl, err = D.fetch( wdir, pair["base"], 1 )
    return ok and D.checkout( wdir, "FETCH_HEAD" ), dl, err[-150:]

LB_REPOS = {}

def config_env( env0, o, ltr, s2 ):
    env = dict( env0, RIPWIRE_LTR_MODEL=o[ltr], RIPWIRE_STAGE2_MODEL=o["null"] )
    if ltr == "r100": env["RIPWIRE_LTR_ROWS"] = "100"
    if s2: env["RIPWIRE_STAGE2"] = s2
    return env

def do_pair( s, pair, wdir, tmp, out, o, acct=None ):
    """acct (a dict, optional) receives download_bytes as soon as the checkout returns, so a later failure still charges it"""
    res = dict( iid=pair["iid"], set=s, repo=pair["repo"], base_commit=pair["base"] )
    q = pair["query"]
    if pair.get( "q_chars" ) is not None and len( q ) != pair["q_chars"]:
        return dict( res, status=f"skip:query length {len( q )} != the dump's {pair['q_chars']}" )
    ok, dl, err = place( s, pair, wdir )
    res["download_bytes"] = dl
    if acct is not None: acct["download_bytes"] = dl
    if not ok: return dict( res, status="skip:checkout " + err )
    env0 = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }; env0["TMPDIR"] = tmp + "/"
    ib = os.path.join( tmp, pair["iid"].replace( "/", "__" ) ); blob = ib + ".rich.ripwirecache"
    t0 = time.perf_counter(); r = D.sh( [ o["bin"], wdir, f"--index-out={ib}", "--top-k=1", "--no-cache" ], env=env0 ); wall = dict( index=round( time.perf_counter() - t0, 3 ) )
    D.drop_tmp_cache( env0 )
    if os.path.exists( ib + ".lean.ripwirecache" ): os.unlink( ib + ".lean.ripwirecache" )
    if r.returncode != 0 or not os.path.exists( blob ): return dict( res, status=f"skip:index failed rc={r.returncode}" )
    cfgs, check = {}, {}
    key = pair["iid"].replace( "/", "__" )
    for name, ltr, s2 in ( c for c in CONFIGS if c[0] in o["configs"] ):
        fd = os.path.join( out, s, "feat", name ); os.makedirs( fd, exist_ok=True )
        ff = os.path.join( tmp, f"{key}.{name}.tsv" )
        env = config_env( env0, o, ltr, s2 )
        keep = D.ext_keep( pair["gold_files"] )   # filtered as parsed: a deep answer can be 400K rows a config
        kept, attrs, w = D.run_for( o["bin"], wdir, blob, q, dict( env, RIPWIRE_STAGE2_FEATURES=ff ), TOPK_DEEP, keep=keep ); wall[name] = round( w, 3 )
        cfgs[name] = dict( ext=[ D.ext_row( i, r ) for i, r in kept ], n_deep=keep.n, notes=E.notes( attrs ), feat=os.path.exists( ff ) )
        if o.get( "check" ):
            off, _, _ = D.run_for( o["bin"], wdir, blob, q, dict( env, RIPWIRE_STAGE2="0" ), "200" )
            ff2 = ff + ".top200"
            D.run_for( o["bin"], wdir, blob, q, dict( env, RIPWIRE_STAGE2_FEATURES=ff2 ), "200" )
            s2, _, _ = D.run_for( o["bin"], wdir, blob, q, { k: v for k, v in env.items() if k != "RIPWIRE_STAGE2_MODEL" }, "200" )   # the shipped table, this block
            check[name] = dict( s2_shipped=[ [ x[0], x[1], x[3] ] for x in s2 ], null_is_off=[ x[1] for x in off ] == [ r[1] for _, r in kept[:200] ],
                                feat_same=os.path.exists( ff ) == os.path.exists( ff2 ) and ( not os.path.exists( ff ) or open( ff, "rb" ).read() == open( ff2, "rb" ).read() ) )   # neither: the task is under the first pass's 200 bytes
        if os.path.exists( ff ):
            D.gzip_file( ff ); shutil.move( ff + ".gz", os.path.join( fd, key + ".tsv.gz" ) )
    if o.get( "check" ):
        sh, _, _ = D.run_for( o["bin"], wdir, blob, q, dict( env0, RIPWIRE_STAGE2="0" ), "200" )
        mine = [ x[1] for x in sh ]
        check["pooled_moved"] = { name: [ x[3] for x in cfgs[name]["ext"][:50] ] != mine[:50] for name in cfgs }
        check["shipped_off_vs_source"] = dict( equal=mine == pair["off"][:len( mine )], top20=mine[:20] == pair["off"][:20],
                                              common_prefix=next( ( i for i, ( a, b ) in enumerate( zip( mine, pair["off"] ) ) if a != b ), min( len( mine ), len( pair["off"] ) ) ) )
        res["check"] = check
    os.unlink( blob )
    return dict( res, status="ok", configs=cfgs, wall=wall )

def read_selection( o ):
    """--configs (which configs each pair runs) into o["configs"], and --allow-devb into ALLOW_DEVB; an unknown name exits"""
    o["configs"] = o.get( "configs", ",".join( c[0] for c in CONFIGS ) ).split( "," )
    unknown = set( o["configs"] ) - { c[0] for c in CONFIGS }
    if unknown: sys.exit( f"redump.py: --configs: unknown {sorted( unknown )}" )
    ALLOW_DEVB.update( x for x in o.get( "allow-devb", "" ).split( "," ) if x )
    if ALLOW_DEVB - { "lb_devB" }: sys.exit( f"redump.py: --allow-devb takes lb_devB only, not {sorted( ALLOW_DEVB - { 'lb_devB' } )}" )

def main():
    wi, nw = int( sys.argv[1] ), int( sys.argv[2] )
    o = E.opts( sys.argv[3:] )
    for k in ( "bin", "r50", "r100", "null", "out" ): o[k] = os.path.abspath( o[k] )
    pause, stop = float( o.get( "pause-gib", "14" ) ), float( o.get( "stop-gib", "12" ) )
    max_dl, max_work = float( o.get( "max-dl-gb", "75" ) ) * 1e9, float( o.get( "max-work-gb", "7" ) ) * 1e9
    read_selection( o )
    M.TITLED = M.title_rule( o["bin"] )   # title + newline + body only for a binary that reads the newline as a space
    LB_REPOS.update( lb_tune=os.path.join( os.environ["RIPWIRE_LEARNED_DATA"], "repos" ),
                     lb_devA=os.path.join( os.environ["LEARNED_FN073"], "devset", "frozen", "repos" ),
                     lb_devB=os.path.join( os.environ["LEARNED_FN073"], "devset", "frozen", "repos" ) )
    out = o["out"]; workroot = os.path.join( out, "work" ); work = os.path.join( workroot, f"w{wi}" ); tmp = os.path.join( work, "tmp" )
    os.makedirs( tmp, exist_ok=True )
    logf = open( os.path.join( out, f"redump_w{wi}.log" ), "a" )
    def say( m ): print( time.strftime( "%F %T " ) + m, file=logf, flush=True )
    jobs = [ ( s, repo, prs ) for s in o["sets"].split( "," ) for repo, prs in jobs_of( s ) ]
    dlf = os.path.join( workroot, f"download_w{wi}.json" )
    dl = json.load( open( dlf ) ) if os.path.exists( dlf ) else {}
    cap, done = int( o.get( "max-pairs", "0" ) ), 0
    say( f"worker {wi}/{nw}: {len( jobs )} repos, {sum( len( j[2] ) for j in jobs )} pairs in {o['sets']}; free {D.free_gib():.1f} GiB" )
    for s, repo, prs in jobs:
        os.makedirs( os.path.join( out, s ), exist_ok=True )
        stem = { p["iid"]: os.path.join( out, s, p["iid"].replace( "/", "__" ) + ".json" ) for p in prs }   # stored as <stem>.gz
        todo = [ p for p in prs if not os.path.exists( stem[p["iid"]] + ".gz" ) ]
        if not todo or not D.claim( s, repo, os.path.join( workroot, "claims" ) ): continue
        wdir = os.path.join( work, repo.replace( "/", "__" ) )
        for pair in todo:
            if cap and done >= cap:
                say( f"--max-pairs={cap} reached" ); shutil.rmtree( wdir, ignore_errors=True ); return
            while True:
                fg = D.free_gib()
                if fg < stop: say( f"STOP: {fg:.1f} GiB free < {stop}" ); shutil.rmtree( wdir, ignore_errors=True ); return
                if fg >= pause: break
                say( f"PAUSE: {fg:.1f} GiB free < {pause}" ); time.sleep( 120 )
            tot = sum( sum( json.load( open( f ) ).values() ) for f in glob.glob( os.path.join( workroot, "download_w*.json" ) ) if f != dlf ) + sum( dl.values() )
            if tot > max_dl:
                say( f"STOP: checkout downloads {tot / 1e9:.2f} GB > {max_dl / 1e9:.0f} GB" ); shutil.rmtree( wdir, ignore_errors=True ); return
            done += 1; t0 = time.time(); acct = {}
            try:
                res = do_pair( s, pair, wdir, tmp, out, o, acct )
            except Exception as e:
                res = dict( iid=pair["iid"], set=s, repo=repo, status=f"fail:{e!r}"[:500], download_bytes=acct.get( "download_bytes", 0 ) )
            got = res.get( "download_bytes", 0 ) or 0
            dl[pair["iid"]] = dl.get( pair["iid"], 0 ) + got; D.dump_atomic( dl, dlf )   # cumulative: a failed pair is fetched again on resume
            res["wall_total"] = round( time.time() - t0, 1 )
            if not res["status"].startswith( "fail" ):
                D.dump_atomic( res, stem[pair["iid"]] ); D.gzip_file( stem[pair["iid"]] )
            wb = 0 if s.startswith( "lb_" ) else D.du_bytes( work )
            say( f"{s} {pair['iid']}: {res['status'][:100]} {res['wall_total']}s dl={got / 2**20:.0f}MiB tot_dl={( tot + got ) / 1e9:.2f}GB "
                 f"work={'clone' if s.startswith( 'lb_' ) else f'{wb / 2**20:.0f}MiB'} free={D.free_gib():.1f}GiB" )
            for f in os.listdir( tmp ):
                p = os.path.join( tmp, f ); shutil.rmtree( p, ignore_errors=True ) if os.path.isdir( p ) else os.unlink( p )
            if wb > max_work:
                say( f"DROP {s} {repo}: work dir {wb / 1e9:.1f} GB > {max_work / 1e9:.0f} GB; its remaining pairs are not run" ); break
        shutil.rmtree( wdir, ignore_errors=True )
    say( "worker done" )

if __name__ == "__main__":
    main()
