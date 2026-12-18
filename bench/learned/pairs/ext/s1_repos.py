#!/usr/bin/env python3
# s1_repos.py — stage 1: top PyPI packages -> GitHub repos (canonical, not a fork, Python share >= 0.8, not an eval/SWE-bench repo).
#   python3 s1_repos.py OUT_DIR [--top=11000]
# Resumable: OUT_DIR/pypi_map.jsonl (one line per package looked up) and OUT_DIR/gql_repos.jsonl (one line per repo key resolved)
# are append-only caches; a rerun only asks for what is missing. Output: OUT_DIR/repos.json (counts per filter step, kept, excluded).
import sys, os, json, re, glob, gzip, time, threading, urllib.request, urllib.error, concurrent.futures
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import common as C
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", ".." ) )   # bench/learned: learned_paths
import learned_paths as LP

TOP_URL = "https://hugovk.github.io/top-pypi-packages/top-pypi-packages-30-days.min.json"
UA = "pair-miner/0.1 (research script; python-urllib)"
PYPI_RPS = 5.0
MIN_PY_SHARE = 0.8
EVAL_ROWS = [ LP.LOCBENCH_ROWS, LP.TUNE_ROWS ] + sorted( glob.glob( os.path.join( LP.HELDOUT, "fresh*", "dataset", "*.json" ) ) )
SWE_BENCH = [ "django/django", "sympy/sympy", "scikit-learn/scikit-learn", "matplotlib/matplotlib", "astropy/astropy", "pydata/xarray",
              "pytest-dev/pytest", "sphinx-doc/sphinx", "psf/requests", "pallets/flask", "mwaskom/seaborn", "pylint-dev/pylint" ]
GH = re.compile( r"https?://(?:www\.)?github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+)", re.I )
NOT_OWNER = { "sponsors", "orgs", "apps", "marketplace", "features", "topics", "settings", "about", "site", "collections", "login", "users" }
KEY_PRIO = [ "source", "source code", "sourcecode", "repository", "code", "github", "git", "homepage", "home", "home page" ]

def http_get( url, tries=4 ):
    for attempt in range( tries ):
        try:
            req = urllib.request.Request( url, headers={ "User-Agent": UA, "Accept-Encoding": "gzip", "Accept": "application/json" } )
            with urllib.request.urlopen( req, timeout=60 ) as r:
                raw = r.read()
                if r.headers.get( "Content-Encoding" ) == "gzip": raw = gzip.decompress( raw )
                return 200, raw
        except urllib.error.HTTPError as e:
            if e.code == 404: return 404, None
            if e.code == 429 or e.code >= 500: time.sleep( 10 * ( attempt + 1 ) ); continue
            return e.code, None
        except Exception:
            time.sleep( 5 * ( attempt + 1 ) )
    return -1, None

def top_packages( out_dir, top ):
    dl = os.path.join( out_dir, "downloads" ); os.makedirs( dl, exist_ok=True )
    f = os.path.join( dl, "top-pypi-packages-30-days.min.json" )
    if not os.path.exists( f ):
        code, raw = http_get( TOP_URL )
        if code != 200: raise SystemExit( f"top-pypi download failed: {code}" )
        open( f + ".tmp", "wb" ).write( raw ); os.replace( f + ".tmp", f )
    rows = json.load( open( f ) )["rows"]
    rows.sort( key=lambda r: -int( r["download_count"] ) )
    return [ r["project"] for r in rows[:top] ]

def norm_repo( owner, name ):
    name = re.sub( r"\.git$", "", name ).rstrip( "." )
    if not owner or not name or owner.lower() in NOT_OWNER or name in ( ".", ".." ): return None
    return f"{owner}/{name}"

def github_of( info ):
    pu = info.get( "project_urls" ) or {}
    items = sorted( pu.items(), key=lambda kv: ( KEY_PRIO.index( kv[0].strip().lower() ) if kv[0].strip().lower() in KEY_PRIO else len( KEY_PRIO ), ) )
    urls = [ ( k, v ) for k, v in items ] + [ ( "home_page", info.get( "home_page" ) ), ( "download_url", info.get( "download_url" ) ) ]
    for k, v in urls:
        if not v or not isinstance( v, str ): continue
        m = GH.search( v )
        if m:
            r = norm_repo( m.group( 1 ), m.group( 2 ) )
            if r: return r, k
    return None, None

class Throttle:
    def __init__( self, rps ): self.gap = 1.0 / rps; self.next = 0.0; self.lock = threading.Lock()
    def wait( self ):
        with self.lock:
            now = time.monotonic(); t = max( now, self.next ); self.next = t + self.gap
        if t > now: time.sleep( t - now )

def pypi_map( out_dir, pkgs ):
    f = os.path.join( out_dir, "pypi_map.jsonl" ); have = {}
    if os.path.exists( f ):
        for line in open( f ):
            try:
                r = json.loads( line )
                if r["status"] != "http -1": have[r["pkg"]] = r          # a transient failure is retried on a rerun
            except Exception: pass
    todo = [ p for p in pkgs if p not in have ]
    C.log( f"# pypi: {len( have )} cached, {len( todo )} to look up" )
    th = Throttle( PYPI_RPS ); wl = threading.Lock(); n = [ 0 ]
    def one( p ):
        th.wait()
        code, raw = http_get( f"https://pypi.org/pypi/{p}/json" )
        if code != 200: return dict( pkg=p, status=f"http {code}", repo=None )
        try:
            info = json.loads( raw )["info"]
        except Exception:
            return dict( pkg=p, status="bad json", repo=None )
        repo, key = github_of( info )
        return dict( pkg=p, status="ok" if repo else "no github url", repo=repo, key=key )
    with open( f, "a" ) as fh, concurrent.futures.ThreadPoolExecutor( 4 ) as ex:
        for r in ex.map( one, todo ):
            with wl:
                fh.write( json.dumps( r ) + "\n" ); fh.flush(); have[r["pkg"]] = r; n[0] += 1
                if n[0] % 500 == 0:
                    C.wait_disk( out_dir ); C.log( f"# pypi {n[0]}/{len( todo )}" )
    return have

REPO_FIELDS = "nameWithOwner isFork isArchived languages(first:10, orderBy:{field:SIZE, direction:DESC}) { totalSize edges { size node { name } } }"

def gql_repos( out_dir, keys ):
    # keys: lowercase "owner/name" -> resolved record (None if not found); cached in gql_repos.jsonl
    f = os.path.join( out_dir, "gql_repos.jsonl" ); have = {}
    if os.path.exists( f ):
        for line in open( f ):
            try:
                r = json.loads( line ); have[r["key"]] = r
            except Exception: pass
    todo = sorted( k for k in keys if k not in have )
    C.log( f"# graphql repos: {len( have )} cached, {len( todo )} to resolve" )
    with open( f, "a" ) as fh:
        for b in range( 0, len( todo ), 50 ):
            chunk = todo[b:b + 50]
            parts = [ f"r{i}: repository(owner:{json.dumps( k.split( '/' )[0] )}, name:{json.dumps( k.split( '/', 1 )[1] )}) {{ {REPO_FIELDS} }}" for i, k in enumerate( chunk ) ]
            d = C.gql( "query { rateLimit { cost remaining resetAt } " + " ".join( parts ) + " }" )
            if d is None or d.get( "data" ) is None:
                C.log( f"# graphql batch {b} failed; left for a rerun" ); continue
            for i, k in enumerate( chunk ):
                node = d["data"].get( f"r{i}" )
                if node is None:
                    rec = dict( key=k, found=False )
                else:
                    langs = { e["node"]["name"]: e["size"] for e in node["languages"]["edges"] }
                    tot = node["languages"]["totalSize"] or 0
                    rec = dict( key=k, found=True, name=node["nameWithOwner"], fork=node["isFork"], archived=node["isArchived"],
                                py_share=round( langs.get( "Python", 0 ) / tot, 4 ) if tot else 0.0, total_size=tot )
                fh.write( json.dumps( rec ) + "\n" ); have[k] = rec
            fh.flush()
            if ( b // 50 ) % 20 == 0: C.log( f"# graphql repos {b + len( chunk )}/{len( todo )}" )
    return have

def eval_repos():
    out = set( r.lower() for r in SWE_BENCH )
    for p in EVAL_ROWS:
        try:
            d = json.load( open( p ) )
        except Exception:
            continue
        rows = d if isinstance( d, list ) else ( d.get( "rows" ) or [] if isinstance( d, dict ) else [] )
        out |= { r["repo"].lower() for r in rows if isinstance( r, dict ) and r.get( "repo" ) }
    return out

def main():
    o, a = C.opts( sys.argv[1:] )
    out_dir = a[0]; os.makedirs( out_dir, exist_ok=True ); top = int( o.get( "top", "11000" ) )
    C.wait_disk( out_dir )   # the filesystem this job writes to, not the one holding the scripts
    pkgs = top_packages( out_dir, top )
    C.log( f"# top packages: {len( pkgs )}" )
    pm = pypi_map( out_dir, pkgs )
    with_gh = [ ( i, p, pm[p]["repo"] ) for i, p in enumerate( pkgs ) if pm.get( p, {} ).get( "repo" ) ]
    keys = { r.lower() for _, _, r in with_gh }
    ev = eval_repos()
    res = gql_repos( out_dir, keys | ev )           # eval repos too, so a renamed/transferred eval repo is excluded by its canonical name
    if len( res ) < len( keys | ev ):
        C.log( "# retrying failed graphql batches once" ); time.sleep( 60 ); res = gql_repos( out_dir, keys | ev )
    counts_unresolved = len( ( keys | ev ) - set( res ) )
    ev_canon = ev | { res[k]["name"].lower() for k in ev if res.get( k, {} ).get( "found" ) }
    counts = dict( packages=len( pkgs ), pypi_ok=sum( 1 for p in pkgs if pm.get( p, {} ).get( "status" ) in ( "ok", "no github url" ) ),
                   with_github_url=len( with_gh ), unique_github_keys=len( keys ) )
    canon = {}            # canonical lower -> dict
    nf = 0
    for rank, p, r in with_gh:
        rec = res.get( r.lower() )
        if not rec or not rec.get( "found" ):
            nf += 1; continue
        c = rec["name"].lower()
        if c not in canon:
            canon[c] = dict( repo=rec["name"], rank=rank, packages=[ p ], fork=rec["fork"], archived=rec["archived"], py_share=rec["py_share"] )
        elif p not in canon[c]["packages"]:
            canon[c]["packages"].append( p )
    counts["packages_repo_not_found"] = nf
    counts["keys_unresolved_after_retry"] = counts_unresolved
    counts["unique_canonical_repos"] = len( canon )
    nofork = { c: v for c, v in canon.items() if not v["fork"] }
    counts["not_fork"] = len( nofork )
    py = { c: v for c, v in nofork.items() if v["py_share"] >= MIN_PY_SHARE }
    counts["python_share_ge_0.8"] = len( py )
    excluded = sorted( v["repo"] for c, v in py.items() if c in ev_canon )
    kept = sorted( ( v for c, v in py.items() if c not in ev_canon ), key=lambda v: v["rank"] )
    counts["excluded_eval_or_swebench"] = len( excluded )
    counts["kept"] = len( kept )
    counts["kept_archived"] = sum( 1 for v in kept if v["archived"] )
    C.write_json_atomic( os.path.join( out_dir, "repos.json" ), dict( counts=counts, min_py_share=MIN_PY_SHARE, eval_repo_names=len( ev_canon ),
                                                                     excluded=excluded, repos=kept ) )
    C.log( "# counts " + json.dumps( counts ) )
    C.log( f"# graphql calls {C.GQL_CALLS[0]}" )

if __name__ == "__main__":
    main()
