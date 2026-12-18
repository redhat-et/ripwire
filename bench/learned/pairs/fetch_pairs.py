#!/usr/bin/env python3
# fetch_pairs.py — issue -> edited-function TRAINING pairs from merged PRs that close an issue (fn074, user-approved fetch 2026-12-15).
#   python3 fetch_pairs.py select OUT_SEL.json          pick the PRs (local only: the miner's cached candidates.json)
#   python3 fetch_pairs.py fetch  OUT_SEL.json OUT.jsonl [--limit=N] [--jobs=2]   GitHub API: the PR diff + the changed .py files at base
# Selection: one closing issue with a non-empty body, <= 10 changed files, NOT an eval instance (Loc-Bench 560, tune 2070, fresh, fresh2,
# fresh3 — by (repo, pr)), at most PER_REPO per repo in salted sha256 order. Gold per pair = the miner's own gold.py rules (gold_by_compare,
# as mine.py builds fresh rows), test files dropped. Nothing is cloned or fetched into any repo: old files come from the contents API, new
# files from applying the hunks. Resumable: OUT.jsonl is appended one record per PR (status ok / skip:<why>), done PRs are skipped.
import sys, os, json, ast, glob, hashlib, subprocess, time, threading, concurrent.futures
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "mine" ) )   # bench/learned/mine: gold, entities, mine
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )
import learned_paths as LP
import gold as GOLD
from entities import is_test_file
import mine as MINE   # split_diff_files / code_patch only (module import runs no mining)

CANDS = os.path.join( LP.TUNE, "candidates.json" )   # mine.py candidates (the tune miner's stage-1 output)
SALT = "fn074-pairs"
PER_REPO = 60
EVAL_ROWS = [ LP.LOCBENCH_ROWS, LP.TUNE_ROWS ] + glob.glob( os.path.join( LP.HELDOUT, "fresh*", "dataset", "*.json" ) )

def issues_of( c ):
    v = c["issues"]
    try:
        return ast.literal_eval( v ) if isinstance( v, str ) else v
    except Exception:
        return []

def require_heldout():
    # an absent held-out set would let its PRs into the selection
    if not any( os.path.basename( os.path.dirname( os.path.dirname( p ) ) ).startswith( "fresh" ) for p in EVAL_ROWS ):
        raise SystemExit( f"fetch_pairs.py: no held-out fresh*/dataset/*.json under {LP.HELDOUT}: cannot exclude the evaluated PRs" )

def base_matches( sp, read_old ):
    # every .py hunk's context and removed lines equal the fetched base
    return all( GOLD.old_side_matches( read_old( oldp ), hl ) for path, ( oldp, newp, hl ) in sp.items() if oldp and path.endswith( ".py" ) )

def eval_prs():
    # every evaluated set must be readable: an unreadable input would let its PRs into the selection
    require_heldout()
    out = set()
    for p in EVAL_ROWS:
        try:
            d = json.load( open( p ) )
        except Exception as e:
            raise SystemExit( f"fetch_pairs.py: cannot read evaluated set {p}: {e}" )
        rows = d if isinstance( d, list ) else ( d.get( "rows" ) or [] if isinstance( d, dict ) else [] )
        for r in rows:
            if isinstance( r, dict ) and "pr_number" in r and "repo" in r:
                out.add( ( r["repo"], str( r["pr_number"] ) ) )
    return out

def select( out ):
    cands = json.load( open( CANDS ) )["cands"]; excl = eval_prs(); per = {}
    ok = []
    for c in cands:
        iss = issues_of( c )
        if len( iss ) != 1 or not ( iss[0].get( "body" ) or "" ).strip(): continue
        if int( c.get( "changed_files" ) or 0 ) > 10: continue
        if ( c["repo"], str( c["pr"] ) ) in excl: continue
        ok.append( c )
    ok.sort( key=lambda c: ( c["repo"], hashlib.sha256( f"{SALT}\0{c['repo']}#{c['pr']}".encode() ).hexdigest() ) )
    sel = []
    for c in ok:
        if per.get( c["repo"], 0 ) >= PER_REPO: continue
        per[c["repo"]] = per.get( c["repo"], 0 ) + 1
        i = issues_of( c )[0]
        sel.append( dict( repo=c["repo"], pr=str( c["pr"] ), base=c["base"], merged=c["merged"], issue_number=i.get( "number" ),
                          issue_created=i.get( "createdAt" ) or i.get( "created" ), title=i.get( "title" ) or "", body=i.get( "body" ) or "" ) )
    json.dump( dict( excluded_eval_prs=len( excl ), eligible=len( ok ), selected=len( sel ), repos=len( per ), pairs=sel ), open( out, "w" ) )
    print( f"excluded eval PRs {len( excl )}; eligible {len( ok )}; selected {len( sel )} from {len( per )} repos" )

# ── the API, rate-limit aware ──
LOCK = threading.Lock(); CALLS = [ 0 ]
def gh( args, raw=False ):
    for attempt in range( 5 ):
        with LOCK:
            CALLS[0] += 1
            if CALLS[0] % 200 == 0: wait_rate()
        p = subprocess.run( [ "gh", "api" ] + args, capture_output=True, text=not raw, timeout=120 )
        if p.returncode == 0: return p.stdout
        err = ( p.stderr if isinstance( p.stderr, str ) else p.stderr.decode( "utf-8", "replace" ) )[-300:]
        if "404" in err or "Not Found" in err: return None
        if "rate limit" in err.lower() or "403" in err or "429" in err:
            wait_rate( force=True ); continue
        time.sleep( 5 * ( attempt + 1 ) )
    return None

def wait_rate( force=False ):
    p = subprocess.run( [ "gh", "api", "rate_limit" ], capture_output=True, text=True )
    try:
        core = json.loads( p.stdout )["resources"]["core"]
    except Exception:
        time.sleep( 60 ); return
    if force or core["remaining"] < 100:
        nap = max( 30, core["reset"] - time.time() + 5 )
        print( f"# rate: remaining {core['remaining']}, sleeping {nap:.0f}s", file=sys.stderr, flush=True )
        time.sleep( nap )

def one( s ):
    repo, pr, base = s["repo"], s["pr"], s["base"]
    diff = gh( [ f"repos/{repo}/pulls/{pr}", "-H", "Accept: application/vnd.github.v3.diff" ] )
    if diff is None: return dict( s, status="skip:diff fetch" )
    patch = MINE.code_patch( diff )
    pyfiles = [ f for f, _ in MINE.split_diff_files( patch ) if f and f.endswith( ".py" ) ]
    if not pyfiles: return dict( s, status="skip:no non-test .py" )
    old = {}
    def read_old( p ):
        if p not in old:
            old[p] = gh( [ f"repos/{repo}/contents/{p}?ref={base}", "-H", "Accept: application/vnd.github.raw" ] )
        return old[p]
    news = {}
    try:
        sp = GOLD.split_patch( patch )
        # baseRefOid can differ from the merge base the diff was taken against: the hunks must match the base, or gold would be
        # read off the wrong lines (s4_fetch.py's guard; this fetcher has no head-reverse fallback, so it skips)
        if not base_matches( sp, read_old ):
            return dict( s, status="skip:patch mismatch" )
        for path, ( oldp, newp, hl ) in sp.items():
            if newp and newp.endswith( ".py" ):
                news[newp] = GOLD.apply_hunks( ( read_old( oldp ) or "" ) if oldp else "", hl )
        ef, af, bad = GOLD.gold_by_compare( patch, read_old, news.get, how="nocomment", deco=False, deleted=True )
    except Exception as e:
        return dict( s, status=f"skip:gold error {type( e ).__name__}" )
    ef = [ e for e in ef if not is_test_file( e.split( ":" )[0] ) ]
    if bad: return dict( s, status="skip:unparsable", edit_functions=ef )
    if not ef: return dict( s, status="skip:no edited function", added_functions=af )
    return dict( s, status="ok", edit_functions=ef, added_functions=af, patch=patch )

def fetch( sel_file, out, limit=None, jobs=2 ):
    sel = json.load( open( sel_file ) )["pairs"]
    done = set()
    if os.path.exists( out ):
        for line in open( out ):
            try:
                r = json.loads( line ); done.add( ( r["repo"], r["pr"] ) )
            except Exception:
                pass
    todo = [ s for s in sel if ( s["repo"], s["pr"] ) not in done ][: limit]
    print( f"# {len( done )} done, {len( todo )} to fetch", flush=True )
    wl = threading.Lock(); n = [ 0 ]; t0 = time.time()
    with open( out, "a" ) as fh, concurrent.futures.ThreadPoolExecutor( jobs ) as ex:
        for r in ex.map( one, todo ):
            with wl:
                fh.write( json.dumps( r ) + "\n" ); fh.flush(); n[0] += 1
                if n[0] % 50 == 0:
                    print( f"# {n[0]}/{len( todo )} in {time.time() - t0:.0f}s, api calls {CALLS[0]}", flush=True )
    print( f"# done {n[0]} in {time.time() - t0:.0f}s, api calls {CALLS[0]}", flush=True )

if __name__ == "__main__":
    opt = { a.split( "=" )[0][2:]: a.split( "=", 1 )[1] for a in sys.argv if a.startswith( "--" ) }
    args = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]
    if args[0] == "select": select( args[1] )
    elif args[0] == "fetch": fetch( args[1], args[2], int( opt["limit"] ) if "limit" in opt else None, int( opt.get( "jobs", "2" ) ) )
