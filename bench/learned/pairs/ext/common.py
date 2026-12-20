#!/usr/bin/env python3
# common.py — shared plumbing for the ext pair miner (fn074): gh GraphQL/REST wrappers that respect BOTH rate budgets,
# the free-disk pause, logging. Auth is the user's existing `gh` login; no token is ever read, printed or stored here.
import sys, os, json, time, shutil, subprocess, threading, datetime

EXT = os.path.dirname( os.path.abspath( __file__ ) )
MIN_FREE_GIB = 10
GQL_FLOOR = 200            # sleep to reset when GraphQL remaining < this
REST_FLOOR = 60            # sleep to reset when REST core remaining < this

def log( *a ):
    print( time.strftime( "%Y-%m-%d %H:%M:%S" ), *a, flush=True )

def opts( argv ):
    o = { a.split( "=" )[0][2:]: ( a.split( "=", 1 )[1] if "=" in a else "1" ) for a in argv if a.startswith( "--" ) }
    return o, [ a for a in argv if not a.startswith( "--" ) ]

def free_gib( path=EXT ):
    return shutil.disk_usage( path ).free / 2**30

def wait_disk( path=EXT ):
    said = 0
    while free_gib( path ) < MIN_FREE_GIB:
        if time.time() - said > 600:
            log( f"# disk: {free_gib( path ):.1f} GiB free < {MIN_FREE_GIB}: paused" ); said = time.time()
        time.sleep( 60 )

def write_json_atomic( path, obj ):
    with open( path + ".tmp", "w" ) as fh:
        json.dump( obj, fh )
    os.replace( path + ".tmp", path )

# ── rate limits ──
RLOCK = threading.Lock()

def rate_status():
    p = subprocess.run( [ "gh", "api", "rate_limit" ], capture_output=True, text=True, timeout=60 )   # free: not counted
    try:
        r = json.loads( p.stdout )["resources"]
        return r["core"], r["graphql"]
    except Exception:
        return None, None

def sleep_until( reset_epoch, why ):
    nap = max( 30, reset_epoch - time.time() + 10 )
    log( f"# rate: {why}; sleeping {nap:.0f}s" )
    time.sleep( nap )

def wait_budget( need_rest=False, need_gql=False, force=False ):
    # one thread at a time checks; the others queue behind the lock (and so also pause)
    with RLOCK:
        core, gql = rate_status()
        if core is None:
            time.sleep( 60 ); return
        # force = the caller just got a rate-limit error; if the primary budget still has room it was a secondary limit: back off 60s
        if need_rest:
            if core["remaining"] < REST_FLOOR: sleep_until( core["reset"], f"REST core remaining {core['remaining']}" )
            elif force: log( f"# rate: REST limited with {core['remaining']} left (secondary); sleeping 60s" ); time.sleep( 60 )
        if need_gql:
            if gql["remaining"] < GQL_FLOOR: sleep_until( gql["reset"], f"GraphQL remaining {gql['remaining']}" )
            elif force: log( f"# rate: GraphQL limited with {gql['remaining']} left (secondary); sleeping 60s" ); time.sleep( 60 )

def _gql_reset_epoch( resetAt ):
    return datetime.datetime.fromisoformat( resetAt.replace( "Z", "+00:00" ) ).timestamp()

GQL_CALLS = [ 0 ]; REST_CALLS = [ 0 ]

def gql( query, variables=None, tries=6 ):
    # -> the response dict ({"data":..., "errors":...}); partial data with errors (e.g. NOT_FOUND aliases) is returned as is.
    # The query should select rateLimit{remaining resetAt}: when remaining < GQL_FLOOR we sleep to the reset here.
    body = json.dumps( { "query": query, "variables": variables or {} } )
    for attempt in range( tries ):
        with RLOCK:
            GQL_CALLS[0] += 1
        p = subprocess.run( [ "gh", "api", "graphql", "--input", "-" ], input=body, capture_output=True, text=True, timeout=180 )
        d = None
        try:
            d = json.loads( p.stdout ) if p.stdout.strip() else None
        except Exception:
            d = None
        err = ( p.stderr or "" )[-400:]
        errs = ( d or {} ).get( "errors" ) or []
        limited = any( ( e.get( "type" ) == "RATE_LIMITED" ) for e in errs if isinstance( e, dict ) ) or "rate limit" in err.lower()
        if limited:
            wait_budget( need_gql=True, force=True )
            continue
        if d is not None and d.get( "data" ) is not None:
            rl = d["data"].get( "rateLimit" )
            if rl and rl.get( "remaining" ) is not None and rl["remaining"] < GQL_FLOOR:
                with RLOCK:
                    sleep_until( _gql_reset_epoch( rl["resetAt"] ), f"GraphQL remaining {rl['remaining']}" )
            return d
        log( f"# gql retry {attempt + 1}: rc={p.returncode} {err.strip()[:200]} {json.dumps( errs )[:200]}" )
        time.sleep( 10 * ( attempt + 1 ) )
    return None

REST_CHECK_EVERY = 25

def rest( args, accept=None ):
    # -> stdout text, or None on 404/422/406 or persistent failure
    for attempt in range( 5 ):
        with RLOCK:
            REST_CALLS[0] += 1; check = REST_CALLS[0] % REST_CHECK_EVERY == 1
        if check:
            wait_budget( need_rest=True )
        cmd = [ "gh", "api" ] + args + ( [ "-H", f"Accept: {accept}" ] if accept else [] )
        p = subprocess.run( cmd, capture_output=True, timeout=180 )
        if p.returncode == 0:
            return p.stdout.decode( "utf-8", "replace" )
        err = p.stderr.decode( "utf-8", "replace" )[-400:]
        if "HTTP 404" in err or "Not Found" in err or "HTTP 422" in err or "HTTP 406" in err or "HTTP 451" in err:
            return None
        if "rate limit" in err.lower() or "HTTP 429" in err:
            wait_budget( need_rest=True, force=True )
            continue
        if "HTTP 403" in err:
            return None
        log( f"# rest retry {attempt + 1}: {err.strip()[:200]}" )
        time.sleep( 5 * ( attempt + 1 ) )
    return None
