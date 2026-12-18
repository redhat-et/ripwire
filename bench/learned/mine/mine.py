#!/usr/bin/env python3
# mine.py — fresh LocBench-style held-out instances (stage 1: candidate PRs from the GitHub GraphQL search API).
#   python3 mine.py candidates OUT.json        one record per merged PR that closes >=1 issue of the same repo
# Window (frozen before mining): issue created >= 2025-03-01 (Loc-Bench V1's newest instance is 2025-02-07; CodeRankEmbed
# was released 2024-12), PR merged in [2025-03-01, 2026-11-30]. Repos = every repo in Loc-Bench V1 (same population).
import json, subprocess, sys, time, os, hashlib
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
ROWS = LP.LOCBENCH_ROWS
ISSUE_MIN = "2025-03-01"
MERGE_WINDOWS = [ ( "2025-03-01", "2025-08-31" ), ( "2025-09-01", "2026-02-28" ), ( "2026-03-01", "2026-11-30" ) ]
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

def gql( q, cursor ):
    args = [ "gh", "api", "graphql", "-f", f"query={Q}", "-F", f"q={q}" ] + ( [ "-F", f"cursor={cursor}" ] if cursor else [] )
    for attempt in range( 6 ):
        p = subprocess.run( args, capture_output=True, text=True )
        if p.returncode == 0:
            d = json.loads( p.stdout )
            if "data" in d and d["data"].get( "search" ) is not None: return d["data"]
        err = ( p.stderr or p.stdout )[-300:]
        print( f"# gql retry {attempt+1}: {err}", file=sys.stderr, flush=True )
        time.sleep( 10 * ( attempt + 1 ) )
    raise SystemExit( f"graphql failed: {q}" )

def candidates( out ):
    rows = json.load( open( ROWS ) )
    repos = sorted( { r["repo"] for r in rows } )
    have = json.load( open( out ) ) if os.path.exists( out ) else { "repos_done": [], "cands": [] }
    for repo in repos:
        if repo in have["repos_done"]: continue
        n_pr = 0
        for lo, hi in MERGE_WINDOWS:
            q = f"repo:{repo} is:pr is:merged linked:issue merged:{lo}..{hi}"
            cursor = None
            while True:
                d = gql( q, cursor ); s = d["search"]
                if s["issueCount"] > 1000 and cursor is None:
                    print( f"# NOTE {repo} {lo}..{hi}: {s['issueCount']} results > 1000 search cap; first 1000 only", file=sys.stderr )
                for pr in s["nodes"]:
                    if not pr: continue
                    n_pr += 1
                    iss = [ i for i in pr["closingIssuesReferences"]["nodes"] if i["repository"]["nameWithOwner"].lower() == repo.lower() ]
                    if not iss: continue
                    have["cands"].append( dict( repo=repo, pr=pr["number"], pr_title=pr["title"], pr_created=pr["createdAt"], merged=pr["mergedAt"],
                                               base=pr["baseRefOid"], base_ref=pr["baseRefName"], head=pr["headRefOid"],
                                               merge_commit=( pr["mergeCommit"] or {} ).get( "oid" ), changed_files=pr["changedFiles"],
                                               additions=pr["additions"], deletions=pr["deletions"],
                                               issues=[ dict( number=i["number"], title=i["title"], body=i["body"], created=i["createdAt"] ) for i in iss ] ) )
                if not s["pageInfo"]["hasNextPage"]: break
                cursor = s["pageInfo"]["endCursor"]
            rl = d["rateLimit"]
            if rl["remaining"] < 200:
                print( f"# rate limit low ({rl}); sleeping until reset", file=sys.stderr, flush=True ); time.sleep( 600 )
        have["repos_done"].append( repo )
        json.dump( have, open( out + ".tmp", "w" ) ); os.replace( out + ".tmp", out )
        print( f"# {repo}: {n_pr} linked merged PRs scanned; total candidates {len( have['cands'] )}; rate remaining {rl['remaining']}", file=sys.stderr, flush=True )

if __name__ == "__main__":
    if sys.argv[1] == "candidates": candidates( sys.argv[2] )

# ── stage 2: candidates -> instances ─────────────────────────────────────────────────────────────────────────────────
# Frozen rule (written before any fresh instance was scored):
#   per repo, candidates in sha256("ripwire-fresh-v1\0" + repo + "#" + pr) order; take the first K that pass:
#   M1 exactly one closing issue of the same repo, issue created >= ISSUE_MIN and <= PR mergedAt, issue body non-empty
#   M2 PR changedFiles <= 30
#   D1 PR diff restricted to non-test files (LocAgent is_test_file) touches >= 1 .py file; Loc-Bench patches carry no
#      test file, so the test part is dropped from `patch` exactly as there
#   D2 the code patch applies at base_commit = PR baseRefOid (context + removed lines verified), else at the merge
#      commit's first parent with the merge commit's own diff; neither -> dropped
#   G1 gold by gold.py gold_by_compare(nocomment, no decorators, deleted counted) — 550/560 exact on Loc-Bench V1 —
#      with 1 <= |edit_functions| <= 10 and <= 5 gold files (Loc-Bench V1's own range)
import concurrent.futures, shutil, threading
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import gold as GOLD
from entities import is_test_file
FROZEN_REPOS = os.path.join( LP.LOCBENCH, "repos" )
SALT = "ripwire-fresh-v1"
MIN_FREE_GB = 15

def sh( args, cwd=None, timeout=1800 ):
    return subprocess.run( args, capture_output=True, text=True, cwd=cwd, timeout=timeout )

def free_gb(): return LP.free_bytes( LP.REPOS ) / 2**30

def wait_disk():
    said = 0
    while free_gb() < MIN_FREE_GB:
        if time.time() - said > 120: print( f"# disk {free_gb():.1f} GiB < {MIN_FREE_GB}: waiting", file=sys.stderr, flush=True ); said = time.time()
        time.sleep( 30 )

def repo_dir( repo ):
    d = os.path.join( LP.REPOS, repo.replace( "/", "__" ) )
    if not os.path.isdir( os.path.join( d, ".git" ) ):
        os.makedirs( os.path.dirname( d ), exist_ok=True )
        src = os.path.join( FROZEN_REPOS, repo.replace( "/", "__" ) )
        if os.path.isdir( os.path.join( src, ".git" ) ): subprocess.run( [ "cp", "-cR", src, d ], check=True )      # APFS clone: shares blobs
        else:
            os.makedirs( d ); sh( [ "git", "init", "-q" ], cwd=d ); sh( [ "git", "remote", "add", "origin", f"https://github.com/{repo}.git" ], cwd=d )
    return d

def have_commit( d, sha ):
    return sh( [ "git", "cat-file", "-e", sha + "^{commit}" ], cwd=d ).returncode == 0

def fetch( d, sha, depth=1 ):
    if have_commit( d, sha ) and depth == 1: return True
    wait_disk()
    return sh( [ "git", "fetch", "-q", "--no-tags", f"--depth={depth}", "origin", sha ], cwd=d ).returncode == 0 and have_commit( d, sha )

def show( d, rev, path ):
    p = subprocess.run( [ "git", "show", f"{rev}:{path}" ], capture_output=True, cwd=d )
    return p.stdout.decode( "utf-8", "replace" ) if p.returncode == 0 else None

def split_diff_files( diff ):
    # -> [(path_for_filter, text_block)] per `diff --git` block
    blocks, cur = [], []
    for line in diff.splitlines( keepends=True ):
        if line.startswith( "diff --git " ) and cur: blocks.append( "".join( cur ) ); cur = []
        cur.append( line )
    if cur: blocks.append( "".join( cur ) )
    out = []
    for b in blocks:
        m = re.match( r"diff --git a/(.+?) b/(.+)$", b.split( "\n", 1 )[0] )
        out.append( ( m.group( 2 ) if m else "", b ) )
    return out

import re
def applies( d, base, patch ):
    # every ' ' and '-' line of every hunk must equal the base file at its position
    for path, ( oldp, newp, hl ) in GOLD.split_patch( patch ).items():
        if not oldp: continue
        src = show( d, base, oldp )
        if src is None: return False
        old = src.split( "\n" ); pos = 0
        for line in hl:
            m = GOLD.HUNK.match( line )
            if m: pos = int( m.group( 1 ) ) - 1; continue
            if line.startswith( "+" ) or line.startswith( "\\" ): continue
            body = line[1:] if line[:1] in ( " ", "-" ) else line
            if pos >= len( old ) or old[pos].rstrip( "\r" ) != body.rstrip( "\r" ): return False
            pos += 1
    return True

def code_patch( diff ):
    keep = [ b for p, b in split_diff_files( diff ) if p and not is_test_file( p ) ]
    return "".join( keep )

def gold_of( d, base, patch ):
    news = {}
    for path, ( oldp, newp, hl ) in GOLD.split_patch( patch ).items():
        if newp: news[newp] = GOLD.apply_hunks( show( d, base, oldp ) if oldp else "", hl )
    return GOLD.gold_by_compare( patch, lambda p: show( d, base, p ), news.get, how="nocomment", deco=False, deleted=True )

def order_key( c ): return hashlib.sha256( f"{SALT}\0{c['repo']}#{c['pr']}".encode() ).hexdigest()

def meta_ok( c ):
    if len( c["issues"] ) != 1: return "M1 issues!=1"
    i = c["issues"][0]
    if not ( i["created"] >= ISSUE_MIN and i["created"] <= c["merged"] ): return "M1 issue date"
    if not ( i["body"] or "" ).strip(): return "M1 empty body"
    if c["changed_files"] > 30: return "M2 >30 files"
    return None

def build_repo( repo, cands, K, log ):
    acc, stats = [], {}
    def bump( k ): stats[k] = stats.get( k, 0 ) + 1
    d = None
    for c in sorted( cands, key=order_key ):
        if len( acc ) >= K: break
        why = meta_ok( c )
        if why: bump( why ); continue
        p = sh( [ "gh", "api", f"repos/{repo}/pulls/{c['pr']}", "-H", "Accept: application/vnd.github.v3.diff" ] )
        if p.returncode != 0: bump( "D0 diff fetch fail" ); continue
        patch = code_patch( p.stdout )
        if not any( f.endswith( ".py" ) for f, _ in split_diff_files( patch ) ): bump( "D1 no non-test .py" ); continue
        d = d or repo_dir( repo )
        base, how = c["base"], "pr-base"
        if not ( fetch( d, base ) and applies( d, base, patch ) ):
            mc = c.get( "merge_commit" )
            ok = False
            if mc and fetch( d, mc, depth=2 ):
                par = sh( [ "git", "rev-parse", mc + "^1" ], cwd=d ).stdout.strip()
                if par and fetch( d, par ):
                    md = sh( [ "git", "diff", "--no-color", "--no-ext-diff", "--full-index", par, mc ], cwd=d ).stdout
                    mp = code_patch( md )
                    if mp and applies( d, par, mp ): base, patch, how, ok = par, mp, "merge-parent", True
            if not ok: bump( "D2 patch does not apply" ); continue
        ef, af, bad = gold_of( d, base, patch )
        ef = [ e for e in ef if not is_test_file( e.split( ":" )[0] ) ]
        nfiles = len( { e.split( ":" )[0] for e in ef } )
        if bad: bump( "G1 unparsable gold file" ); continue
        if not ( 1 <= len( ef ) <= 10 and nfiles <= 5 ): bump( "G1 gold size" ); continue
        i = c["issues"][0]
        acc.append( dict( repo=repo, instance_id=f"{repo.replace( '/', '__' )}-{c['pr']}", base_commit=base, patch=patch, test_patch="",
                          problem_statement=f"{i['title']}\n{i['body']}", hints_text="", created_at=i["created"], issue_number=i["number"],
                          pr_number=c["pr"], pr_merged_at=c["merged"], base_source=how,
                          edit_functions=ef, added_functions=af, edit_functions_length=len( ef ) ) )
        bump( "accepted" )
    log( f"# {repo}: accepted {len( acc )}/{K} from {len( cands )} candidates; {stats}" )
    return repo, acc, stats

def build( cands_file, out, K ):
    cands = json.load( open( cands_file ) )["cands"]
    by = {}
    for c in cands: by.setdefault( c["repo"], [] ).append( c )
    done = json.load( open( out ) ) if os.path.exists( out ) else dict( K=K, repos={} )
    assert done["K"] == K
    lock = threading.Lock()
    def log( s ):
        with lock: print( s, file=sys.stderr, flush=True )
    todo = [ r for r in sorted( by ) if r not in done["repos"] ]
    with concurrent.futures.ThreadPoolExecutor( max_workers=4 ) as ex:
        for repo, acc, stats in ex.map( lambda r: build_repo( r, by[r], K, log ), todo ):
            with lock:
                done["repos"][repo] = dict( instances=acc, stats=stats )
                json.dump( done, open( out + ".tmp", "w" ) ); os.replace( out + ".tmp", out )
    n = sum( len( v["instances"] ) for v in done["repos"].values() )
    log( f"# build done: {n} instances from {sum( 1 for v in done['repos'].values() if v['instances'] )} repos" )

if __name__ == "__main__" and sys.argv[1] == "build": build( sys.argv[2], sys.argv[3], int( sys.argv[4] ) )
