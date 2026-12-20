#!/usr/bin/env python3
# run_packview.py — the lane5 (R11/R12) measurement: does --pack-task's file view (R11) and MCP body de-duplication (R12) make
# answers more TERMINAL per token? docs/METHODOLOGY.md §9 makes terminality the objective; the live meter needs sessions, so this
# uses the offline proxy of docs/research/answer-completeness.md §1.2, row "a body or its lines": a gold function is COMPLETE in
# an answer when its whole definition text (name line through end line, from the source at the base commit) is a substring of
# one served body run. An answer is body-terminal when every gold function is complete (strict) / at least one is (any).
#
#   R11 arms:  off / on / default (RIPWIRE_PACK_FILE_VIEW=0|1|unset; default is ON since 2026-12-18), one --pack-task=<problem statement> per task, at --token-budget B for each B.
#   R12 arms:  one MCP session per task, three DIFFERENT related calls (pack_task on the full statement, on the title, on title +
#              the first 300 characters of the body); RIPWIRE_MCP_BODY_DEDUP=0 vs default, each with the file view off and on. Bytes summed over the session; the
#              union of gold functions delivered whole is compared (a note replaces only what the session already received).
#
# Inputs (none committed): the dev rows json, an id list, the frozen clones; each base commit is extracted with `git archive`
# (read-only on the clone) into a scratch dir that is deleted after the task.
#   run_packview.py --bin BIN --rows ROWS.json --ids IDS.txt --repos DIR --out OUT.jsonl [--budgets 6000,16000] [-j 4] [--limit N]
import argparse, concurrent.futures as cf, json, os, re, shutil, subprocess, sys, tempfile

CDATA = re.compile( r"<!\[CDATA\[(.*?)\]\]>", re.S )

def body_runs( doc ):
    """Every served body run: a <b>'s CDATA chain, an <fv whole=1>'s CDATA, each <v>'s CDATA. Split CDATA chains are joined."""
    runs = []
    for m in re.finditer( r'<(b|v|fv) [^>]*?(?<!/)>((?:<!\[CDATA\[.*?\]\]>)+)', doc, re.S ):
        runs.append( "".join( CDATA.findall( m.group( 2 ) ) ) )
    return runs

def run_ok( argv, what, ok_rc=( 0, ), **kw ):
    """subprocess.run that refuses a failed measurement: an exit outside ok_rc raises, so the task is recorded as an
    error (one() catches it) instead of scoring whatever the failed process printed."""
    r = subprocess.run( argv, capture_output=True, text=True, **kw )
    if r.returncode not in ok_rc:
        raise RuntimeError( "%s exited %d: %s" % ( what, r.returncode, r.stderr.strip()[-200:] ) )
    return r

def owner_match( q, n ):
    """Does a --defs row named n (its qualified name, e.g. "B.run") define the gold function q ("pkg/m.py:B.run" -> "B.run")?
    Exact, or the gold is qualified deeper than the row (gold "Outer.Inner.go", row "Inner.go"); a bare row name never
    matches a qualified gold, nor a qualified row a bare gold."""
    return n == q or ( "." in n and q.endswith( "." + n ) )

def gold_spans( binp, root, gold, env ):
    """{gold: [(path, l, e)]} from --defs (up to 16 names per call), filtered to the gold's own file and then to its
    owner: of the file's definitions of the leaf name, the ones whose qualified name owner_match()es the gold, or the
    file's only one when none does (the file alone then picks it). A.run and B.run in one file never share a span."""
    leaves = {}
    for g in gold:
        path, q = g.split( ":", 1 )
        leaf = q.split( "." )[-1]
        if leaf == "__init__" and "." in q:
            leaf = "__init__"
        leaves.setdefault( leaf, [] ).append( ( g, path ) )
    cands = { g: [] for g in gold }
    for q, n, path, l, e in defs_rows( binp, root, sorted( leaves ), env ):
        for g, gpath in leaves.get( q, [] ):
            if path == gpath:
                cands[g].append( ( n, path, l, e ) )
    return { g: owned_spans( g.split( ":", 1 )[1], cs ) for g, cs in cands.items() }

def defs_rows( binp, root, names, env ):
    """(asked name, row's qualified name, path, line, end line) for every --defs row, 16 names per call."""
    rows = []
    for i in range( 0, len( names ), 16 ):
        # --limit lifts the 16-row window per name, so a common leaf (run, get) cannot cut the gold's own row.
        # Exit 1 is --defs' answer when NO name of the call is defined (root found="0"); any other failure raises.
        r = run_ok( [ binp, root, "--defs=" + ",".join( names[i:i + 16] ), "--limit=1000000", "--legend=compact" ], "--defs",
                    ok_rc=( 0, 1 ), env=env, timeout=600 )
        if r.returncode == 1 and not re.search( r'<defs [^>]*found="0"', r.stdout ):
            raise RuntimeError( "--defs exited 1 without a found=0 answer: " + r.stderr.strip()[-200:] )
        for nm in re.finditer( r'<name q="([^"]*)"[^>]*>(.*?)</name>', r.stdout, re.S ):
            for d in re.finditer( r'<d n="([^"]*)"[^>]*?p="([^"]*):(\d+)"[^>]*?e="(\d+)"', nm.group( 2 ) ):
                rows.append( ( nm.group( 1 ), d.group( 1 ), d.group( 2 ), int( d.group( 3 ) ), int( d.group( 4 ) ) ) )
    return rows

def owned_spans( q, cands ):
    """[(path, l, e)] of the candidates (qualified name, path, l, e) in the gold's file that define q: those whose name
    owner_match()es, or the file's only candidate when none does."""
    owned = [ c for c in cands if owner_match( q, c[0] ) ]
    return [ c[1:] for c in ( owned or ( cands if len( cands ) == 1 else [] ) ) ]

def span_text( root, path, l, e ):
    try:
        lines = open( os.path.join( root, path ), encoding="utf-8", errors="replace" ).read().split( "\n" )
    except OSError:
        return None
    return "\n".join( lines[l - 1:e] )

def complete( runs, texts ):
    return any( t is not None and len( t ) > 0 and any( t in r for r in runs ) for t in texts )

def est_tokens( doc ):
    m = re.search( r'est_tokens="(\d+)"', doc )
    return int( m.group( 1 ) ) if m else None

def mcp_session( binp, root, tasks, env ):
    """The answers to tasks, in order, from one --mcp session. The process must exit 0, and every request id must
    come back exactly once as a successful result (no JSON-RPC error, no isError tool result), or this raises: a failed
    call must not read as an empty answer that delivered nothing."""
    reqs = [ { "jsonrpc": "2.0", "id": 0, "method": "initialize", "params": { "protocolVersion": "2024-11-05", "capabilities": {}, "clientInfo": { "name": "packview", "version": "1" } } } ]
    for i, t in enumerate( tasks ):
        reqs.append( { "jsonrpc": "2.0", "id": i + 1, "method": "tools/call", "params": { "name": "pack_task", "arguments": { "path": root, "task": t } } } )
    r = run_ok( [ binp, "--mcp" ], "--mcp session", input="\n".join( json.dumps( x ) for x in reqs ) + "\n", env=env, timeout=1800 )
    got = {}
    for line in r.stdout.splitlines():
        if not line.strip():
            continue
        o = json.loads( line )
        if "id" not in o:
            continue   # a notification
        if o["id"] in got:
            raise RuntimeError( "--mcp answered id %r twice" % ( o["id"], ) )
        if "result" not in o or o["result"].get( "isError" ):
            raise RuntimeError( "--mcp id %r failed: %s" % ( o["id"], json.dumps( o.get( "error", o.get( "result" ) ) )[:200] ) )
        got[o["id"]] = o["result"]
    want = list( range( len( tasks ) + 1 ) )
    if sorted( got ) != want:
        raise RuntimeError( "--mcp answered ids %r, expected %r" % ( sorted( got ), want ) )
    return [ got[i]["content"][0]["text"] for i in want[1:] ]

def r11_arms( a, tree, task, gold, texts, env, rec ):
    """R11: one --pack-task per budget per arm (off / on / default = the knob unset, the shipped path) into rec."""
    for b in a.budgets:
        on_doc = None
        for arm, val in ( ( "off", "0" ), ( "on", "1" ), ( "default", None ) ):
            e2 = dict( env, RIPWIRE_PACK_FILE_VIEW=val ) if val is not None else { k: v for k, v in env.items() if k != "RIPWIRE_PACK_FILE_VIEW" }
            r = run_ok( [ a.bin, tree, "--pack-task=" + task, "--token-budget=" + str( b ), "--legend=compact" ], "--pack-task (%s, %d)" % ( arm, b ), env=e2, timeout=1800 )
            doc = r.stdout
            done = [ g for g in gold if texts[g] and complete( body_runs( doc ), texts[g] ) ]
            fv = re.search( r'<fv p="([^"]*)" lines="([^"]*)" conc="([^"]*)" whole="(\d)"', doc )
            rec[f"{arm}{b}"] = { "bytes": len( doc.encode() ), "est": est_tokens( doc ), "complete": len( done ), "rc": r.returncode,
                                  "fv": fv.groups() if fv else None,
                                  "gold_file_whole": bool( fv and fv.group( 4 ) == "1" and any( fv.group( 1 ) == g.split( ":", 1 )[0] for g in gold ) ) }
            if arm == "on":
                on_doc = doc
            elif arm == "default":
                rec[f"{arm}{b}"]["identical_to_on"] = doc == on_doc


def extract( repo, commit, tree ):
    """`git archive COMMIT | tar -x -C TREE` as two argument-vector processes (no shell: a path or a row value is never
    shell text). Returns None, or the failure (both exit statuses are checked) as text."""
    with tempfile.TemporaryFile() as gerr, tempfile.TemporaryFile() as terr:
        git = subprocess.Popen( [ "git", "-C", repo, "archive", "--format=tar", commit, "--" ], stdout=subprocess.PIPE, stderr=gerr )
        try:
            tar = subprocess.run( [ "tar", "-x", "-f", "-", "-C", tree ], stdin=git.stdout, stderr=terr, timeout=900 )
        finally:
            git.stdout.close()
            grc = git.wait( timeout=900 )
        if grc != 0 or tar.returncode != 0:
            gerr.seek( 0 ); terr.seek( 0 )
            return "git archive rc=%d tar rc=%d: %s" % ( grc, tar.returncode, ( gerr.read() + terr.read() ).decode( "utf-8", "replace" )[-200:] )
    return None

def one( a, row ):
    rid = row["instance_id"]
    repo = os.path.join( a.repos, row["repo"].replace( "/", "__" ) )
    work = tempfile.mkdtemp( prefix="pv_", dir=a.scratch )
    rec = { "id": rid, "repo": row["repo"] }
    try:
        tree = os.path.join( work, "t" )
        os.makedirs( tree )
        err = extract( repo, row["base_commit"], tree )
        if err:
            rec["error"] = "archive: " + err
            return rec
        env = dict( os.environ, RIPWIRE_CACHE_DIR=os.path.join( work, "cache" ) )
        gold = [ g for g in row["edit_functions"] if ":" in g ]
        spans = gold_spans( a.bin, tree, gold, env )
        texts = { g: [ span_text( tree, p, l, e ) for p, l, e in spans[g] ] for g in gold }
        rec["gold"] = len( gold )
        rec["gold_located"] = sum( 1 for g in gold if texts[g] )
        task = row["problem_statement"]
        r11_arms( a, tree, task, gold, texts, env, rec )
        title = task.split( "\n", 1 )[0]
        body = task.split( "\n", 1 )[1] if "\n" in task else ""
        calls = [ task, title, ( title + " " + body[:300] ).strip() ]
        for arm, val, view in ( ( "dedup_off", "0", "0" ), ( "dedup_on", "1", "0" ), ( "dedup_off_fv", "0", "1" ), ( "dedup_on_fv", "1", "1" ) ):
            ans = mcp_session( a.bin, tree, calls, dict( env, RIPWIRE_MCP_BODY_DEDUP=val, RIPWIRE_PACK_FILE_VIEW=view ) )
            delivered = set()
            for doc in ans:
                runs = body_runs( doc )
                delivered |= { g for g in gold if texts[g] and complete( runs, texts[g] ) }
            rec[arm] = { "bytes": [ len( d.encode() ) for d in ans ], "notes": sum( len( re.findall( r' rep="\d+"', d ) ) for d in ans ),
                         "delivered": len( delivered ) }
        return rec
    except Exception as ex:   # a task that fails is reported, never silently dropped
        rec["error"] = repr( ex )[:300]
        return rec
    finally:
        shutil.rmtree( work, ignore_errors=True )

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument( "--bin", required=True ); ap.add_argument( "--rows", required=True ); ap.add_argument( "--ids", required=True )
    ap.add_argument( "--repos", required=True ); ap.add_argument( "--out", required=True ); ap.add_argument( "--scratch", default=tempfile.gettempdir() )
    ap.add_argument( "--budgets", default="6000,16000" ); ap.add_argument( "-j", type=int, default=4 ); ap.add_argument( "--limit", type=int, default=0 )
    a = ap.parse_args()
    a.bin = os.path.abspath( a.bin )
    a.budgets = [ int( x ) for x in a.budgets.split( "," ) ]
    rows = { r["instance_id"]: r for r in json.load( open( a.rows ) ) }
    ids = [ l.strip() for l in open( a.ids ) if l.strip() ]
    if a.limit:
        ids = ids[:a.limit]
    with open( a.out, "w" ) as fo, cf.ThreadPoolExecutor( a.j ) as ex:
        for rec in ex.map( lambda i: one( a, rows[i] ), ids ):
            fo.write( json.dumps( rec ) + "\n" ); fo.flush()
            print( rec["id"], "ERR " + rec["error"] if "error" in rec else "", file=sys.stderr )

if __name__ == "__main__":
    main()
