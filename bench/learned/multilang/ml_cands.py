#!/usr/bin/env python3
# ml_cands.py — stage 2: merged PRs that close exactly one issue, per repo, for one language. The scan is pairs/ext/s2_cands.py's
# scan_repo (its GraphQL query, newest first, the same "one closing issue in the same repo with a non-empty body" rule) with mine.py's
# M2 file cap (<= 30 changed files) and at most MAX_KEEP kept per repo over at most MAX_PAGES pages. Then the brief's issue rule: the
# problem statement (title + "\n" + body, stripped) has >= 100 characters.
# Repos are walked in repos.json's salted order until KEEP_REPOS repos have >= MIN_CANDS candidates (or the list ends).
#   ml_cands.py LANG [--keep-repos=60] [--min-cands=6] [--max-pages=4]
# Resumable: a repo's candidates are appended to cands.jsonl in one write, then the repo (with its count) to repos_done.jsonl.
import os, sys, json, time
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M
C = M.C
import s2_cands as S2   # pairs/ext (on ml_common's path)

S2.MAX_KEEP = 40
S2.MAX_FILES = 30
MIN_ISSUE = 100

def main():
    o, a = C.opts( sys.argv[1:] )
    lang = a[0]; d = M.lang_dir( lang )
    keep_repos = int( o.get( "keep-repos", "60" ) ); min_cands = int( o.get( "min-cands", "6" ) ); max_pages = int( o.get( "max-pages", "4" ) )
    repos = [ r["repo"] for r in json.load( open( os.path.join( d, "repos.json" ) ) )["repos"] ]
    donef = os.path.join( d, "repos_done.jsonl" )
    M.heal_tail( donef ); M.heal_tail( os.path.join( d, "cands.jsonl" ) )   # an interrupted last record must not glue onto the next append
    done = { r["repo"]: r for r in M.jsonl( donef ) }
    good = sum( 1 for r in done.values() if r["n"] >= min_cands )
    C.log( f"# {lang}: {len( repos )} repos listed, {len( done )} scanned, {good} with >= {min_cands} candidates" )
    t0 = time.time(); failed = []
    for repo in repos:
        if good >= keep_repos: break
        if repo in done: continue
        kept, scanned, pages, note = S2.scan_repo( repo, max_pages )
        if note.startswith( "search failed" ):
            C.log( f"# {repo}: {note}; skipped this run" ); failed.append( repo ); continue
        short = sum( 1 for c in kept if len( M.problem_statement( c["issues"][0]["title"], c["issues"][0]["body"] ).strip() ) < MIN_ISSUE )
        kept = [ c for c in kept if len( M.problem_statement( c["issues"][0]["title"], c["issues"][0]["body"] ).strip() ) >= MIN_ISSUE ]
        with open( os.path.join( d, "cands.jsonl" ), "a" ) as fh:
            fh.write( "".join( json.dumps( dict( c, lang=lang ) ) + "\n" for c in kept ) )
        rec = dict( repo=repo, n=len( kept ), scanned=scanned, pages=pages, short_issue=short, note=note )
        with open( donef, "a" ) as fh:
            fh.write( json.dumps( rec ) + "\n" )
        done[repo] = rec; good += len( kept ) >= min_cands
        C.log( f"# {lang} {repo}: scanned {scanned} in {pages} pages, kept {len( kept )} (short issue {short}) {note}; "
               f"good repos {good}/{keep_repos}; gql {C.GQL_CALLS[0]}; {time.time() - t0:.0f}s" )
    C.log( f"# {lang} done: {len( done )} repos scanned, {good} with >= {min_cands} candidates" )
    if failed and good < keep_repos:   # unfinished: a nonzero exit keeps ml_run.sh from caching this stage as done
        C.log( f"# {lang}: {len( failed )} repo search(es) failed and the target of {keep_repos} good repos is not met; rerun to retry" )
        sys.exit( 2 )

if __name__ == "__main__":
    main()
