#!/usr/bin/env python3
# s2_cands.py — stage 2: per kept repo, GraphQL search `repo:X is:pr is:merged linked:issue` newest first (mine.py's query and fields),
# keeping PRs with exactly one closing issue IN THE SAME REPO with a non-empty body and changedFiles <= 10; stop a repo at 120 kept.
#   python3 s2_cands.py OUT_DIR [--max-repos=N] [--max-pages=N]
# The search API caps a query at 1000 results; when a repo hits that cap before 120 keeps, the next window is `created:<OLDEST_SEEN`.
# Resumable: a repo's kept PRs are appended to OUT_DIR/cands.jsonl in one write, then the repo is appended to OUT_DIR/repos_done.txt;
# a rerun skips done repos (a repo interrupted mid-way is redone; stage 3 dedupes by (repo, pr)).
import sys, os, json, time
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import common as C

MAX_KEEP = 120
MAX_FILES = 10
MIN_GAP_S = 1.0           # spacing between search queries (secondary-limit courtesy)
Q = """query($q:String!, $cursor:String) {
  rateLimit { cost remaining resetAt }
  search(query:$q, type:ISSUE, first:50, after:$cursor) {
    issueCount
    pageInfo { hasNextPage endCursor }
    nodes { ... on PullRequest {
      number title createdAt mergedAt baseRefOid baseRefName headRefOid additions deletions changedFiles
      mergeCommit { oid }
      closingIssuesReferences(first:5) { nodes { number title body createdAt repository { nameWithOwner } } }
    } }
  }
}"""
LAST = [ 0.0 ]

def search( q, cursor ):
    gap = time.time() - LAST[0]
    if gap < MIN_GAP_S: time.sleep( MIN_GAP_S - gap )
    d = C.gql( Q, dict( q=q, cursor=cursor ) )
    LAST[0] = time.time()
    if d is None or ( d.get( "data" ) or {} ).get( "search" ) is None: return None, d
    return d["data"]["search"], d

def scan_repo( repo, max_pages ):
    kept, seen, scanned, pages, before, note = [], set(), 0, 0, None, ""
    while len( kept ) < MAX_KEEP:
        q = f"repo:{repo} is:pr is:merged linked:issue sort:created-desc" + ( f" created:<{before}" if before else "" )
        cursor, in_window, oldest = None, 0, None
        while len( kept ) < MAX_KEEP:
            s, raw = search( q, cursor ); pages += 1
            if s is None:
                errs = json.dumps( ( raw or {} ).get( "errors" ) or "no response" )[:200]
                return kept, scanned, pages, f"search failed: {errs}"
            for pr in s["nodes"]:
                if not pr or pr["number"] in seen: continue
                seen.add( pr["number"] ); scanned += 1; in_window += 1
                oldest = pr["createdAt"] if oldest is None or pr["createdAt"] < oldest else oldest
                iss = [ i for i in pr["closingIssuesReferences"]["nodes"] if i["repository"]["nameWithOwner"].lower() == repo.lower() ]
                if len( iss ) != 1 or not ( iss[0]["body"] or "" ).strip(): continue
                if int( pr["changedFiles"] or 0 ) > MAX_FILES: continue
                i = iss[0]
                kept.append( dict( repo=repo, pr=pr["number"], pr_title=pr["title"], pr_created=pr["createdAt"], merged=pr["mergedAt"],
                                   base=pr["baseRefOid"], base_ref=pr["baseRefName"], head=pr["headRefOid"],
                                   merge_commit=( pr["mergeCommit"] or {} ).get( "oid" ), changed_files=pr["changedFiles"],
                                   additions=pr["additions"], deletions=pr["deletions"],
                                   issues=[ dict( number=i["number"], title=i["title"], body=i["body"], created=i["createdAt"] ) ] ) )
                if len( kept ) >= MAX_KEEP: break
            if max_pages and pages >= max_pages: return kept, scanned, pages, "max pages"
            if not s["pageInfo"]["hasNextPage"]: break
            cursor = s["pageInfo"]["endCursor"]
        if len( kept ) >= MAX_KEEP: break
        # window exhausted: a new window only if the search capped it (>= 1000 results seen in it and more exist)
        if in_window >= 1000 and s["issueCount"] > in_window and oldest and oldest != before:
            before = oldest; note = "windowed"; continue
        break
    return kept, scanned, pages, note

def main():
    o, a = C.opts( sys.argv[1:] )
    out_dir = a[0]; max_repos = int( o.get( "max-repos", "0" ) ); max_pages = int( o.get( "max-pages", "0" ) )
    repos = [ r["repo"] for r in json.load( open( os.path.join( out_dir, "repos.json" ) ) )["repos"] ]
    if max_repos: repos = repos[:max_repos]
    donef = os.path.join( out_dir, "repos_done.txt" )
    done = set( l.strip() for l in open( donef ) ) if os.path.exists( donef ) else set()
    todo = [ r for r in repos if r not in done ]
    C.log( f"# repos {len( repos )}: {len( done )} done, {len( todo )} to scan" )
    t0 = time.time(); tot_kept = 0; failed = []
    queue = [ ( r, 1 ) for r in todo ]
    for n, ( repo, attempt ) in enumerate( queue, 1 ):
        C.wait_disk( out_dir )
        kept, scanned, pages, note = scan_repo( repo, max_pages )
        if note.startswith( "search failed" ):
            if attempt == 1: queue.append( ( repo, 2 ) )       # one more try at the end of this run
            else: failed.append( repo )
            C.log( f"# {repo}: {note} (attempt {attempt}; not marked done)" ); continue
        with open( os.path.join( out_dir, "cands.jsonl" ), "a" ) as fh:
            fh.write( "".join( json.dumps( c ) + "\n" for c in kept ) ); fh.flush()
        with open( donef, "a" ) as fh:
            fh.write( repo + "\n" )
        tot_kept += len( kept )
        C.log( f"# [{n}/{len( queue )}] {repo}: scanned {scanned} in {pages} pages, kept {len( kept )} {note}; run total {tot_kept}; "
               f"gql calls {C.GQL_CALLS[0]}; {time.time() - t0:.0f}s" )
    C.log( f"# done: {len( todo )} repos, kept {tot_kept}, gql calls {C.GQL_CALLS[0]}; still failing after 2 tries: {len( failed )} {failed[:20]}" )
    if failed:   # unfinished scans: a nonzero exit keeps run_ext.sh from caching this stage as done; the next run retries only these
        sys.exit( 2 )

if __name__ == "__main__":
    main()
