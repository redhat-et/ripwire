#!/usr/bin/env python3
# ml_fetch.py — stage 3: per repo, candidates in salted order sha256("ripwire-ml-pairs\0" + repo + "#" + pr); for each, the PR diff (one REST
# call, the same endpoint as s4_fetch.py); keep the first PER_REPO that pass the diff rules:
#   - not doc-only / config-only: at least one changed non-test file has a code extension ripwire indexes (ml_common.CODE_EXTS);
#   - at least one MODIFIED (not added) non-test file of the language's own extensions, so gold can exist at base;
#   - the diff is not empty and not refused (GitHub answers 406 for very large diffs).
# Gold, the > 20 edited functions rule and the patch-at-base check need the checkout and ripwire's own spans: stage 4 (ml_dump.py).
#   ml_fetch.py LANG [--per-repo=15] [--min-cands=6] [--jobs=2]
# Resumable: pairs.jsonl gets one record per fetched PR (status ok / skip:<why>); done (repo, pr) are not fetched again.
import os, sys, json, re, time, hashlib, threading, concurrent.futures
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M
C = M.C

SALT = "ripwire-ml-pairs"
DIFF_HDR = re.compile( r"^diff --git a/(.+?) b/(.+)$" )

def files_of( diff ):
    """-> [(old, new, added, deleted)] per file block of a git diff"""
    out, cur = [], None
    for line in diff.splitlines():
        m = DIFF_HDR.match( line )
        if m:
            cur = [ m.group( 1 ), m.group( 2 ), False, False ]; out.append( cur ); continue
        if cur is None: continue
        if line.startswith( "new file mode" ): cur[2] = True
        elif line.startswith( "deleted file mode" ): cur[3] = True
        elif line.startswith( "@@" ): cur = None          # headers end at the first hunk
    return [ tuple( f ) for f in out ]

def classify( diff, lang ):
    fs = files_of( diff )
    if not fs: return "skip:empty diff", {}
    exts = M.LANGS[lang]["exts"]
    code = sorted( { f[1] for f in fs if not f[3] and M.is_code_file( f[1] ) } | { f[0] for f in fs if not f[2] and M.is_code_file( f[0] ) } )
    tests = sorted( { f[1] for f in fs if M.is_test_file( f[1] ) } )
    langmod = sorted( { f[0] for f in fs if not f[2] and not f[3] and not M.is_test_file( f[0] ) and M.ext_of( f[0] ) in exts } )
    info = dict( n_files=len( fs ), code_files=code, test_files=len( tests ), lang_modified=langmod )
    if not code: return "skip:doc/config only", info
    if not langmod: return "skip:no modified non-test file of the language", info
    return "ok", info

def key( repo, pr ): return hashlib.sha256( f"{SALT}\0{repo}#{pr}".encode() ).hexdigest()

def one( c, lang ):
    C.wait_disk()
    diff = C.rest( [ f"repos/{c['repo']}/pulls/{c['pr']}" ], accept="application/vnd.github.v3.diff" )
    i = c["issues"][0]
    r = dict( iid=M.iid_of( c["repo"], c["pr"] ), lang=lang, repo=c["repo"], pr=c["pr"], base=c["base"], head=c.get( "head" ),
              merge_commit=c.get( "merge_commit" ), merged=c.get( "merged" ), pr_title=c.get( "pr_title" ), changed_files=c.get( "changed_files" ),
              issue_number=i["number"], issue_created=i.get( "created" ), title=i.get( "title" ) or "", body=i.get( "body" ) or "" )
    if diff is None: return dict( r, status="skip:diff fetch (none or refused)" )
    st, info = classify( diff, lang )
    r.update( info, status=st )
    if st == "ok": r["patch"] = diff
    return r

def main():
    o, a = C.opts( sys.argv[1:] )
    lang = a[0]; d = M.lang_dir( lang )
    per_repo = int( o.get( "per-repo", "15" ) ); min_cands = int( o.get( "min-cands", "6" ) ); jobs = int( o.get( "jobs", "2" ) )
    good = { r["repo"] for r in M.jsonl( os.path.join( d, "repos_done.jsonl" ) ) if r["n"] >= min_cands }
    by = {}
    for c in M.jsonl( os.path.join( d, "cands.jsonl" ) ):
        if c["repo"] in good: by.setdefault( c["repo"], {} )[str( c["pr"] )] = c
    out = os.path.join( d, "pairs.jsonl" )
    M.heal_tail( out )   # an interrupted last record must not glue onto the next append
    prev = M.jsonl( out )
    done = { ( r["repo"], str( r["pr"] ) ) for r in prev }
    nok = {}
    for r in prev:
        if r["status"] == "ok": nok[r["repo"]] = nok.get( r["repo"], 0 ) + 1
    st = {}; wl = threading.Lock(); t0 = time.time()
    C.log( f"# {lang}: {len( by )} repos, {sum( len( v ) for v in by.values() )} candidates; {len( done )} fetched before" )
    with open( out, "a" ) as fh, concurrent.futures.ThreadPoolExecutor( jobs ) as ex:
        for repo in sorted( by ):
            order = sorted( by[repo].values(), key=lambda c: key( repo, c["pr"] ) )
            todo = [ c for c in order if ( repo, str( c["pr"] ) ) not in done ]
            pos = 0
            while nok.get( repo, 0 ) < per_repo and pos < len( todo ):
                batch = todo[pos: pos + min( jobs, per_repo - nok.get( repo, 0 ) )]; pos += len( batch )
                for r in ex.map( lambda c: one( c, lang ), batch ):
                    with wl:
                        fh.write( json.dumps( r ) + "\n" ); fh.flush()
                        k = r["status"].split( " (" )[0]; st[k] = st.get( k, 0 ) + 1
                        if r["status"] == "ok": nok[repo] = nok.get( repo, 0 ) + 1
            C.log( f"# {lang} {repo}: ok {nok.get( repo, 0 )}/{per_repo}; run {json.dumps( st )}; rest {C.REST_CALLS[0]}; {time.time() - t0:.0f}s" )
    C.log( f"# {lang} done: ok {sum( nok.values() )} in {sum( 1 for v in nok.values() if v )} repos; {json.dumps( st )}" )

if __name__ == "__main__":
    main()
