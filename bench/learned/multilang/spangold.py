#!/usr/bin/env python3
# spangold.py — gold functions from ripwire's OWN symbol spans, one rule for every language. Taken from run_multiswe_screen.py's
# changed_lines / defs_spans / parse_defs / gold_functions (that file stays byte-identical to its research original; this is the shared,
# importable form with no module-level side effects):
#   every non-added gold file's changed BASE lines (removed lines; for a pure insertion, the base lines either side of it) map to the
#   OUTERMOST fn/method span of ripwire's index that contains them (start line from the candidates export l=, end line from
#   --defs=<path:name> e=). An insertion between two functions maps to none, so added functions are never gold.
#   One departure from that original: --defs runs with --limit, so a name binding more than 16 definitions keeps them all (the original's
#   default window cut the rest, this file's own row among them); gold_functions records what the 16-row window would have changed.
import os, re, subprocess, collections

FNK = { "fn", "method" }
HUNK_RE = re.compile( r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@' )
DIFF_HDR_RE = re.compile( r'^diff --git a/(.+?) b/(.+)$' )
D_RE = re.compile( r'<d\b([^>]*)/?>' )
A_RE = re.compile( r'(\w+)="([^"]*)"' )

def sh( args, cwd=None, env=None, timeout=1800 ):
    return subprocess.run( args, cwd=cwd, env=env, capture_output=True, text=True, timeout=timeout )

def relpath( repo, raw ):
    base = os.path.realpath( repo )
    real = os.path.realpath( raw if os.path.isabs( raw ) else os.path.join( base, raw ) )
    p = os.path.relpath( real, base ).replace( os.sep, "/" )
    return raw.replace( os.sep, "/" ) if p == ".." or p.startswith( "../" ) else p

def changed_lines( patch ):
    """file -> dict(removed=set(base lines), ins=[(before, after)] base lines bracketing each pure insertion run, added=bool)"""
    out, cur, base = {}, None, None
    for line in patch.splitlines():
        m = DIFF_HDR_RE.match( line )
        if m:
            cur = out.setdefault( m.group( 1 ), dict( removed=set(), ins=[], added=False ) ); base = None; continue
        if cur is None: continue
        if line.startswith( "new file mode" ): cur["added"] = True; continue
        h = HUNK_RE.match( line )
        if h:
            base = int( h.group( 1 ) ); cnt = h.group( 2 )
            if cnt == "0": base += 1            # "-N,0": the insertion goes after base line N
            continue
        if base is None or line.startswith( "\\" ): continue
        c = line[:1]
        if c == "-": cur["removed"].add( base ); base += 1
        elif c == "+":
            if not cur["ins"] or cur["ins"][-1] != ( base - 1, base ): cur["ins"].append( ( base - 1, base ) )
        else: base += 1
    return out

def unesc( x ): return x.replace( "&lt;", "<" ).replace( "&gt;", ">" ).replace( "&quot;", '"' ).replace( "&apos;", "'" ).replace( "&amp;", "&" )

NAME_RE = re.compile( r'<name\b[^>]*>(.*?)</name>', re.S )
W16 = 16                                # --defs's default per-name window: rows past it are cut unless --limit widens it

def parse_defs( xml, repo, path, window=None ):
    """(start, end|None, name) of every fn/method row IN path; window=K keeps only each <name>'s first K rows (what the default window,
    K=16, would have shown: same order, since --limit only widens the page)"""
    out = set()
    rows = [ m for b in NAME_RE.finditer( xml ) for m in list( D_RE.finditer( b.group( 1 ) ) )[:window] ] if window else D_RE.finditer( xml )
    for m in rows:
        a = dict( A_RE.findall( m.group( 1 ) ) )
        p = unesc( a.get( "p", "" ) ); e = a.get( "e" )
        if ":" not in p or a.get( "t" ) not in FNK: continue
        f, _, ln = p.rpartition( ":" )
        if relpath( repo, f ) != path: continue
        try: out.add( ( int( ln ), int( e ) if e else None, unesc( a.get( "n", "" ) ) ) )
        except ValueError: pass
    return out

def defs_spans( binp, repo, blob, path, names, env=None ):
    """--defs=<path:name> (16 selectors per call, --limit wide enough that no row is cut): every definition row of those names IN this
    file, as (start, end, name); rows without e= (ripwire's extent_suspect / unknown extent) come back as (start, None, name).
    -> (rows, rows the default 16-row window would have kept, selectors whose lookup failed even one by one). Without --limit a name binding >16 definitions (a header prototype tied
    to every amalgamation copy, 17+ same-file overloads or String() methods) loses the rows past 16, this file's own among them."""
    out, w16, failed = set(), set(), []
    names = sorted( set( names ) )
    def one( sel ):
        r = sh( [ binp, repo, "--defs=" + sel, f"--cache={blob}", "--def-sigs=off", "--limit=100000" ], env=env )
        if r.returncode == 0: out.update( parse_defs( r.stdout, repo, path ) ); w16.update( parse_defs( r.stdout, repo, path, W16 ) )
        return r.returncode == 0
    for i in range( 0, len( names ), 16 ):
        chunk = names[i:i + 16]
        if one( ",".join( f"{path}:{n}" for n in chunk ) ): continue
        for n in chunk:                         # one by one, so one unparseable selector does not lose the batch
            if not one( f"{path}:{n}" ): failed.append( n )
    return out, w16, failed

def gold_functions( binp, repo, blob, rows, gold_files, ch, env=None ):
    """rows: [(path, id, kind, line, name)] of a full candidates list; ch: changed_lines() of a diff against the checked-out base.
    -> ([(path, canon id)] in order, stats, [(path, canon id, row line, span start, span end)] one per distinct span). The canon id alone
    can name several rows (Java ids are bare method names: overloads share one), so a row is gold by (path, row line).
    Only names with a row at or above the file's last changed line are looked up: a span starts at its row's line (true of all 16,439
    spans of the first six languages), so a span starting below every changed line contains none of them. stats w16_* say what the
    default 16-row --defs window (the rule before --limit) would have changed."""
    by_file = collections.defaultdict( list )
    for p, cid, k, l, n in rows:
        if k in FNK and p in gold_files: by_file[p].append( ( l, n, cid ) )
    gold, stat, spans = [], collections.Counter(), []
    gold16 = []
    for p in gold_files:
        c = ch.get( p )
        if not c or c["added"]: continue
        if not c["removed"] and not c["ins"]: continue
        last = max( list( c["removed"] ) + [ a for _, a in c["ins"] ] )
        cands = [ x for x in by_file[p] if x[0] <= last ]
        stat["names_pruned_below_last_change"] += len( { n for l, n, _ in by_file[p] } - { n for _, n, _ in cands } )
        defs, defs16, failed = defs_spans( binp, repo, blob, p, [ n for _, n, _ in cands ], env ) if cands else ( set(), set(), [] )
        if failed: stat["defs_lookup_failed"] += len( failed )   # the gold may miss these names' spans: the caller must not accept it
        stat["w16_rows_cut"] += len( defs - defs16 )
        hit, st_ = _outer_hits( defs, cands, c )
        stat.update( st_ )
        for s in hit:
            key = ( p, s[2] )
            if key not in gold: gold.append( key )
            sp = ( p, s[2], s[3], s[0], s[1] )
            if sp not in spans: spans.append( sp )
        for s in _outer_hits( defs16, cands, c )[0]:
            if ( p, s[2] ) not in gold16: gold16.append( ( p, s[2] ) )
    if gold16 != gold: stat["w16_gold_differs"] = 1
    return gold, dict( stat ), spans

def _outer_hits( defs, cands, c ):
    """the outermost known span around each changed line or insertion bracket -> ([(start, end, canon, row line)], stats)"""
    stat = collections.Counter()
    known, unknown = [], []
    for st, en, n in sorted( defs, key=lambda d: ( d[0], d[1] or 0, d[2] ) ):
        if en is None: unknown.append( st ); continue
        ids = [ ( l, cid ) for l, nn, cid in cands if st <= l <= en and ( nn == n or n.endswith( ( '::' + nn, '.' + nn, '#' + nn ) ) ) ]
        if not ids: stat["def_without_row"] += 1; continue
        if min( ids )[0] != st: stat["row_line_not_span_start"] += 1
        known.append( ( st, en, min( ids )[1], min( ids )[0] ) )
    stat["spans_known"] += len( known ); stat["spans_unknown"] += len( unknown )
    def outer( lo, hi ):
        enc = [ s for s in known if s[0] <= lo and hi <= s[1] ]
        return min( enc, key=lambda s: ( s[0], -s[1], s[2] ) ) if enc else None
    hit = []
    for lo, hi, what in [ ( L, L, "removed" ) for L in sorted( c["removed"] ) ] + [ ( b, a, "insert" ) for b, a in c["ins"] ]:
        o = outer( lo, hi )
        if o: hit.append( o ); stat[what + "_in_fn"] += 1
        elif any( u <= hi for u in unknown ): stat[what + "_unmapped_after_unknown_span"] += 1
        else: stat[what + "_outside_fn"] += 1
    return hit, stat

def qual( path, name, canon ):
    """lbscore's qual: the canon's parts after the path, dot-joined (.__init__ folded into the class)"""
    parts = canon.split( "::" ); q = ".".join( parts[1:] ) if len( parts ) >= 2 and parts[0] == path else name
    return q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
