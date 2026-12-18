#!/usr/bin/env python3
# s4_fetch.py — stage 4: per selected PR, the diff (1 REST call) + the changed .py files' OLD contents at the base commit (1 batched
# GraphQL query) -> gold edit_functions exactly as fetch_pairs.py one() (gold.py gold_by_compare(nocomment, deco=False, deleted=True),
# test files dropped). New contents = the hunks applied to the old contents.
#   python3 s4_fetch.py OUT_DIR [--limit=N] [--jobs=2] [--wait-log=PATH] [--spread]
# --wait-log: do not start until PATH has a line starting with `exit=` (the first fetch shares the REST budget); polled every 3 min.
# Guard (local, no API call): the hunks' context/removed lines must match the base blob. baseRefOid is the base branch tip, not the
# merge base the diff was taken against; when they disagree, ONE more GraphQL query reads the files at the PR head instead and the
# old file is the head file with the hunks reverse-applied (consistent with the diff by construction; record old_from="head-reverse").
# Neither matches -> skip:patch mismatch. A truncated/binary/oversize blob -> skip:oversize.
# Resumable: OUT_DIR/pairs_ext.jsonl is appended one record per PR (status ok / skip:<why>); done (repo, pr) are skipped on rerun.
import sys, os, json, re, time, threading, concurrent.futures
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "mine" ) )   # bench/learned/mine: gold, entities, mine
import common as C
import gold as GOLD
from entities import is_test_file
import mine as MINE   # split_diff_files / code_patch only (module import runs no mining)

MAX_BLOB = 1_000_000

def blobs( repo, rev, paths ):
    # -> ({path: text or None-if-absent}, oversize: bool) via ONE GraphQL query; None on API failure
    owner, name = repo.split( "/", 1 )
    vs = { f"e{i}": f"{rev}:{p}" for i, p in enumerate( paths ) }
    q = ( "query(" + ", ".join( f"${k}:String!" for k in vs ) + ") { rateLimit { cost remaining resetAt } "
          f"repository(owner:{json.dumps( owner )}, name:{json.dumps( name )}) {{ "
          + " ".join( f"f{i}: object(expression:$e{i}) {{ ... on Blob {{ text isTruncated isBinary byteSize }} }}" for i in range( len( paths ) ) )
          + " } }" )
    d = C.gql( q, vs )
    if d is None or ( d.get( "data" ) or {} ).get( "repository" ) is None: return None, False
    out, over = {}, False
    for i, p in enumerate( paths ):
        b = d["data"]["repository"].get( f"f{i}" )
        if b is None or "byteSize" not in b:
            out[p] = None; continue
        if b.get( "isTruncated" ) or b.get( "isBinary" ) or b.get( "text" ) is None or ( b.get( "byteSize" ) or 0 ) > MAX_BLOB:
            over = True; out[p] = None; continue
        out[p] = b["text"]
    return out, over

def matches( src, hl, side ):
    # side "old": ' ' and '-' lines must equal src at the -a positions; side "new": ' ' and '+' lines at the +c positions
    lines = src.split( "\n" ); pos = 0
    for line in hl:
        m = GOLD.HUNK.match( line )
        if m:
            pos = int( m.group( 1 if side == "old" else 3 ) ) - 1; continue
        if line.startswith( "\\" ) or line.startswith( "+" if side == "old" else "-" ): continue
        body = line[1:] if line[:1] in ( " ", "-", "+" ) else line
        if pos >= len( lines ) or lines[pos].rstrip( "\r" ) != body.rstrip( "\r" ): return False
        pos += 1
    return True

def reverse_hunks( hl ):
    out = []
    for line in hl:
        m = GOLD.HUNK.match( line )
        if m:
            a, b, c, d = m.group( 1 ), m.group( 2 ), m.group( 3 ), m.group( 4 )
            out.append( f"@@ -{c}{',' + d if d is not None else ''} +{a}{',' + b if b is not None else ''} @@" ); continue
        if line.startswith( "+" ): out.append( "-" + line[1:] )
        elif line.startswith( "-" ): out.append( "+" + line[1:] )
        else: out.append( line )
    return out

def one( s ):
    repo, pr, base, head = s["repo"], s["pr"], s["base"], s.get( "head" )
    C.wait_disk()
    diff = C.rest( [ f"repos/{repo}/pulls/{pr}" ], accept="application/vnd.github.v3.diff" )
    if diff is None: return dict( s, status="skip:diff fetch" )
    patch = MINE.code_patch( diff )
    pyfiles = [ f for f, _ in MINE.split_diff_files( patch ) if f and f.endswith( ".py" ) ]
    if not pyfiles: return dict( s, status="skip:no non-test .py" )
    try:
        sp = { path: v for path, v in GOLD.split_patch( patch ).items() if path.endswith( ".py" ) }
    except Exception as e:
        return dict( s, status=f"skip:patch parse {type( e ).__name__}" )
    olds = sorted( { oldp for oldp, newp, hl in sp.values() if oldp } )
    old_txt, news, old_from = {}, {}, "base"
    if olds:
        got, over = blobs( repo, base, olds )
        if got is None: return dict( s, status="skip:blob fetch" )
        if over: return dict( s, status="skip:oversize" )
        old_txt = got
    ok_base = all( ( old_txt.get( oldp ) is not None and matches( old_txt[oldp], hl, "old" ) ) for oldp, newp, hl in sp.values() if oldp )
    if ok_base:
        for oldp, newp, hl in sp.values():
            if newp: news[newp] = GOLD.apply_hunks( ( old_txt.get( oldp ) or "" ) if oldp else "", hl )
    else:
        if not head: return dict( s, status="skip:patch mismatch" )
        newps = sorted( { newp for oldp, newp, hl in sp.values() if newp } )
        got, over = blobs( repo, head, newps ) if newps else ( {}, False )
        if got is None: return dict( s, status="skip:patch mismatch (head blob fetch)" )
        if over: return dict( s, status="skip:oversize" )
        if not all( got.get( newp ) is not None and matches( got[newp], hl, "new" ) for oldp, newp, hl in sp.values() if newp ):
            return dict( s, status="skip:patch mismatch" )
        old_txt, old_from = {}, "head-reverse"
        for oldp, newp, hl in sp.values():
            if newp: news[newp] = got[newp]
            if oldp: old_txt[oldp] = GOLD.apply_hunks( got[newp] if newp else "", reverse_hunks( hl ) )
    try:
        ef, af, bad = GOLD.gold_by_compare( patch, old_txt.get, news.get, how="nocomment", deco=False, deleted=True )
    except Exception as e:
        return dict( s, status=f"skip:gold error {type( e ).__name__}" )
    ef = [ e for e in ef if not is_test_file( e.split( ":" )[0] ) ]
    if bad: return dict( s, status="skip:unparsable", edit_functions=ef, old_from=old_from )
    if not ef: return dict( s, status="skip:no edited function", added_functions=af, old_from=old_from )
    return dict( s, status="ok", edit_functions=ef, added_functions=af, patch=patch, old_from=old_from )

def wait_for_log( path ):
    said = 0
    while True:
        try:
            if any( l.startswith( "exit=" ) for l in open( path, errors="replace" ) ): return
        except FileNotFoundError:
            pass
        if time.time() - said > 1800:
            C.log( f"# waiting for an exit= line in {path} (the first fetch shares the REST budget)" ); said = time.time()
        time.sleep( 180 )

def main():
    o, a = C.opts( sys.argv[1:] )
    out_dir = a[0]; limit = int( o["limit"] ) if "limit" in o else None; jobs = int( o.get( "jobs", "2" ) )
    if o.get( "wait-log" ): wait_for_log( o["wait-log"] ); C.log( f"# {o['wait-log']} has exit=; starting" )
    sel = json.load( open( os.path.join( out_dir, "sel_ext.json" ) ) )["pairs"]
    out = os.path.join( out_dir, "pairs_ext.jsonl" ); done = set()
    if os.path.exists( out ):
        for line in open( out ):
            try:
                r = json.loads( line ); done.add( ( r["repo"], r["pr"] ) )
            except Exception:
                pass
    todo = [ s for s in sel if ( s["repo"], s["pr"] ) not in done ]
    if o.get( "spread" ):                       # smoke: round-robin across repos so a small --limit samples several repos
        by = {}
        for s in todo: by.setdefault( s["repo"], [] ).append( s )
        todo = [ s for grp in zip( *[ g + [ None ] * ( max( map( len, by.values() ) ) - len( g ) ) for g in by.values() ] ) for s in grp if s ]
    todo = todo[:limit]
    C.log( f"# {len( done )} done, {len( todo )} to fetch" )
    wl = threading.Lock(); n = [ 0 ]; st = {}; t0 = time.time()
    with open( out, "a" ) as fh, concurrent.futures.ThreadPoolExecutor( jobs ) as ex:
        for r in ex.map( one, todo ):
            with wl:
                fh.write( json.dumps( r ) + "\n" ); fh.flush(); n[0] += 1
                k = r["status"].split( " (" )[0]; st[k] = st.get( k, 0 ) + 1
                if n[0] % 100 == 0 or n[0] == len( todo ):
                    C.log( f"# {n[0]}/{len( todo )} in {time.time() - t0:.0f}s; rest {C.REST_CALLS[0]} gql {C.GQL_CALLS[0]}; "
                           + json.dumps( dict( sorted( st.items(), key=lambda kv: -kv[1] ) ) ) )
    C.log( f"# done {n[0]} in {time.time() - t0:.0f}s; rest {C.REST_CALLS[0]} gql {C.GQL_CALLS[0]}; " + json.dumps( st ) )

if __name__ == "__main__":
    main()
