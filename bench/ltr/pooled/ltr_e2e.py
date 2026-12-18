#!/usr/bin/env python3
# ltr_e2e.py — END TO END on a mined dev split: the first pass and stage 2 run inside the binary, on a fresh checkout, instead of replayed
# from dumps. Per pair (its dump's base commit and full-issue query): one shallow checkout, one index blob (in this worker's tmp, deleted
# after the pair), and four --for runs of ONE binary, --format=candidates --top-k=200:
#   ss  the shipped first pass and the shipped stage 2 (the defaults)
#   ps  RIPWIRE_LTR_MODEL=<pooled first pass>                   sp  RIPWIRE_STAGE2_MODEL=<pooled stage 2>          pp  both
#   cf  a configuration given whole as --cf=VAR=VALUE;VAR=VALUE (RIPWIRE_ variables only), e.g. the re-dump's chosen first pass, block and refit
#   ltr_e2e.py WORKER NWORKERS --split=devB --langs=c,cpp,...|py2b --bin=BIN --ltr=FILE --s2=FILE --out=DIR [--stop-gib=12] [--max-dl-gb=40] [--max-pairs=N]
#              [--arms=ss,ps,sp,pp] [--cf=...]   (--arms picks which arms run, in this order; --ltr / --s2 are needed only by the arms that read them)
#              [--max-total-dl-gb=G --prior-dl=GLOB]   (a cap over every worker's downloads, DIR/work/download_w*.json, plus the ledgers
#              GLOB names, e.g. an earlier run's work/download_w*.json: checked before every pair, as redump.py does)
# py2b = Python round 2's dev-B directory (LEARNED_MULTILANG_PY/python_devB). Repos are split between workers by (index % NWORKERS);
# a repo's pairs share one git dir, deleted when they are done. Out: DIR/<lang>/<iid>.json {arms: {ss, ps, sp, pp: rows [p, id, k, l, n]} (the dumps' run rows are
# [p, id, k, l]),
# notes (each arm's reorder notes, which say which table ran), wall, download_bytes}; resumable (a pair with its json is not run again).
# Guards: free disk before every pair (stop below --stop-gib), this worker's checkout downloads (stop past --max-dl-gb), and one checkout
# at a time. The query is checked against the dump's (q_chars): a pair whose query differs is skipped and logged.
import os, sys, json, time, shutil, glob, collections
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "learned", "multilang" ) )
import ml_common as M
import ml_dump as D

def opts( argv ):
    return dict( a[2:].split( "=", 1 ) for a in argv if a.startswith( "--" ) and "=" in a )

def lang_dir( lang ):
    if lang == "py2b":
        return os.path.join( os.environ["LEARNED_MULTILANG_PY"], "python_devB" )
    return M.lang_dir( lang )

ARMS = ( ( "ss", {} ), ( "ps", { "ltr": 1 } ), ( "sp", { "s2": 1 } ), ( "pp", { "ltr": 1, "s2": 1 } ), ( "cf", { "cf": 1 } ) )
DEFAULT_ARMS = "ss,ps,sp,pp"

def cf_env( spec ):
    """--cf's VAR=VALUE;VAR=VALUE as a dict; a file value is made absolute so the run's cwd does not matter"""
    env = {}
    for kv in ( x for x in spec.split( ";" ) if x ):
        k, v = kv.split( "=", 1 )
        if not k.startswith( "RIPWIRE_" ): raise SystemExit( f"--cf: {k} is not a RIPWIRE_ variable" )
        env[k] = os.path.abspath( v ) if os.path.isfile( v ) else v
    return env

def run_opts( argv ):
    """the run's options: --arms checked and split, --cf read into cf_env, every path made absolute"""
    o = opts( argv )
    o["arms"] = o.get( "arms", DEFAULT_ARMS ).split( "," )
    unknown = set( o["arms"] ) - { a[0] for a in ARMS }
    if unknown: raise SystemExit( f"--arms: unknown {sorted( unknown )}" )
    o["cf_env"] = cf_env( o.get( "cf", "" ) )
    if "cf" in o["arms"] and not o["cf_env"]: raise SystemExit( "--arms has cf but --cf is empty" )
    for k in ( "bin", "ltr", "s2", "out" ):
        if k in o: o[k] = os.path.abspath( o[k] )
    return o

def ledger_total( pattern, skip=None ):
    """bytes in every download ledger ({iid: bytes} json) the glob names, except skip"""
    return sum( sum( json.load( open( f ) ).values() ) for f in sorted( glob.glob( pattern ) ) if f != skip ) if pattern else 0

def notes( attrs ):
    """the reorder clauses of a candidates answer's header (which table ran, how many rows it moved)"""
    return { k: v for k, v in attrs.items() if "rerank" in v or "stage 2" in v or "stage-2" in v } if attrs else {}

def do_pair( pr, dump, wdir, tmp, o, acct=None ):
    """acct (a dict, optional) receives download_bytes as soon as the fetch returns, so a later failure still charges it"""
    res = dict( iid=pr["iid"], lang=dump["lang"], repo=pr["repo"], base_commit=dump["base_commit"] )
    ps = M.problem_statement( pr["title"], pr["body"] ); q = M.query_of( ps, 10**9 )
    if len( q ) != dump.get( "q_chars" ): return dict( res, status=f"skip:query length {len( q )} != the dump's {dump.get( 'q_chars' )}" )
    ok, dl, err = D.fetch( wdir, dump["base_commit"], 1 )
    res["download_bytes"] = dl
    if acct is not None: acct["download_bytes"] = dl
    if not ok or not D.checkout( wdir, "FETCH_HEAD" ): return dict( res, status="skip:fetch " + err[-150:] )
    env0 = { k: v for k, v in os.environ.items() if not k.startswith( "RIPWIRE_" ) }; env0["TMPDIR"] = tmp + "/"
    ib = os.path.join( tmp, pr["iid"] ); blob = ib + ".rich.ripwirecache"
    t0 = time.perf_counter(); r = D.sh( [ o["bin"], wdir, f"--index-out={ib}", "--top-k=1", "--no-cache" ], env=env0 ); wall = dict( index=round( time.perf_counter() - t0, 3 ) )
    D.drop_tmp_cache( env0 )
    if os.path.exists( ib + ".lean.ripwirecache" ): os.unlink( ib + ".lean.ripwirecache" )
    if r.returncode != 0 or not os.path.exists( blob ): return dict( res, status=f"skip:index failed rc={r.returncode}" )
    arms, att = {}, {}
    for name, use in ( a for n in o["arms"] for a in ARMS if a[0] == n ):
        env = dict( env0 )
        if use.get( "ltr" ): env["RIPWIRE_LTR_MODEL"] = o["ltr"]
        if use.get( "s2" ): env["RIPWIRE_STAGE2_MODEL"] = o["s2"]
        if use.get( "cf" ): env.update( o["cf_env"] )
        rows, attrs, w = D.run_for( o["bin"], wdir, blob, q, env, "200" )
        arms[name] = [ [ x[0], x[1], x[2], x[3], x[4] ] for x in rows ]; att[name] = attrs; wall[name] = round( w, 3 )
    os.unlink( blob )
    return dict( res, status="ok", arms=arms, attrs=att, wall=wall )

def main():
    wi, nw = int( sys.argv[1] ), int( sys.argv[2] )
    o = run_opts( sys.argv[3:] )
    M.TITLED = M.title_rule( o["bin"] )   # title + newline + body only for a binary that reads the newline as a space (as redump.py)
    stop, max_dl = float( o.get( "stop-gib", "12" ) ), float( o.get( "max-dl-gb", "40" ) ) * 1e9
    max_tot = float( o.get( "max-total-dl-gb", "inf" ) ) * 1e9; prior = ledger_total( o.get( "prior-dl" ) )
    dlf = os.path.join( o["out"], "work", f"download_w{wi}.json" )
    dl = json.load( open( dlf ) ) if os.path.exists( dlf ) else {}
    work = os.path.join( o["out"], "work", f"w{wi}" ); tmp = os.path.join( work, "tmp" ); os.makedirs( tmp, exist_ok=True )
    logf = open( os.path.join( o["out"], f"e2e_w{wi}.log" ), "a" )
    def say( s ): print( time.strftime( "%F %T " ) + s, file=logf, flush=True )
    jobs = []
    for lang in o["langs"].split( "," ):
        d = lang_dir( lang ); os.makedirs( os.path.join( o["out"], lang ), exist_ok=True )
        ids = { l.strip() for l in open( os.path.join( d, f"{o['split']}_ids.txt" ) ) if l.strip() }
        by = collections.defaultdict( list )
        for pr in M.jsonl( os.path.join( d, "pairs.jsonl" ) ):
            if pr["iid"] in ids: by[pr["repo"]].append( pr )
        for repo in sorted( by ): jobs.append( ( lang, d, repo, sorted( by[repo], key=lambda r: ( r.get( "merged" ) or "", int( r["pr"] ) ) ) ) )
    mine = [ j for i, j in enumerate( jobs ) if i % nw == wi ]
    dl_tot, done, cap = 0, 0, int( o.get( "max-pairs", "0" ) )   # --max-pairs: a smoke run stops after N pairs (0 = all)
    say( f"worker {wi}/{nw}: {len( mine )} repos, {sum( len( j[3] ) for j in mine )} pairs" )
    for lang, d, repo, prs in mine:
        todo = [ p for p in prs if not os.path.exists( os.path.join( o["out"], lang, p["iid"] + ".json" ) ) ]
        if not todo: continue
        wdir = os.path.join( work, repo.replace( "/", "__" ) )
        os.makedirs( wdir, exist_ok=True )
        D.git( wdir, "init", "-q" ); D.git( wdir, "remote", "add", "origin", f"https://github.com/{repo}.git" )
        for pr in todo:
            dump = json.load( open( os.path.join( d, "dump", pr["iid"] + ".json" ) ) )
            if dump.get( "status" ) != "ok": continue
            if cap and done >= cap:
                say( f"--max-pairs={cap} reached" ); shutil.rmtree( wdir, ignore_errors=True ); return
            done += 1
            fg = D.free_gib()
            tot = prior + ledger_total( os.path.join( o["out"], "work", "download_w*.json" ), dlf ) + sum( dl.values() )
            if fg < stop or dl_tot > max_dl or tot > max_tot:
                say( f"STOP: {fg:.1f} GiB free (floor {stop}), {dl_tot / 1e9:.2f} GB downloaded (cap {max_dl / 1e9:.0f}), "
                     f"{tot / 1e9:.2f} GB in all with the prior ledgers (cap {max_tot / 1e9:.2f})" ); shutil.rmtree( wdir, ignore_errors=True ); return
            t0 = time.time(); acct = {}
            try:
                res = do_pair( pr, dump, wdir, tmp, o, acct )
            except Exception as e:
                res = dict( iid=pr["iid"], lang=lang, repo=repo, status=f"fail:{e!r}"[:500], download_bytes=acct.get( "download_bytes", 0 ) )
            got = res.get( "download_bytes", 0 ) or 0
            dl_tot += got
            dl[pr["iid"]] = dl.get( pr["iid"], 0 ) + got; D.dump_atomic( dl, dlf )   # cumulative: a failed pair is fetched again on resume
            res["wall_total"] = round( time.time() - t0, 1 )
            if not res["status"].startswith( "fail" ):
                D.dump_atomic( res, os.path.join( o["out"], lang, pr["iid"] + ".json" ) )
            say( f"{lang} {pr['iid']}: {res['status'][:100]} {res['wall_total']}s dl={( res.get( 'download_bytes' ) or 0 ) / 2**20:.0f}MiB "
                 f"tot_dl={( tot + got ) / 1e9:.2f}GB work={D.du_bytes( work ) / 2**20:.0f}MiB free={fg:.1f}GiB" )
            for f in os.listdir( tmp ):
                p = os.path.join( tmp, f ); shutil.rmtree( p, ignore_errors=True ) if os.path.isdir( p ) else os.unlink( p )
        shutil.rmtree( wdir, ignore_errors=True )
    say( "worker done" )

if __name__ == "__main__":
    main()
