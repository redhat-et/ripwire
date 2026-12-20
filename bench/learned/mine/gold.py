#!/usr/bin/env python3
# gold.py — Loc-Bench-style gold from a unified diff + the old/new file contents.
#   edit_functions : "path:Func" / "path:Class.method" (depth <= 1; nested defs fold into their outermost
#                    function/method) whose OLD-file span contains a removed line or an insertion point
#   added_functions: same naming, present in the NEW file and absent from the OLD one
# Rules were fitted against Loc-Bench V1's own 560 rows (see validate_gold.py) before any fresh row was mined.
import ast, re

HUNK = re.compile( r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@' )

def split_patch( patch ):
    # -> {path: (old_path, new_path, [hunk lines...])} for modified/added/deleted files
    # Header state is tracked apart from the new path: a deleted file (+++ /dev/null) keeps its removed lines, and once a hunk has
    # started a `--- ` line is removed content (e.g. a removed `-- option` line), not a file header; `diff --git` ends the file.
    out, cur, have_new, in_hunk = {}, None, False, False
    for line in patch.splitlines():
        if line.startswith( "diff --git " ):
            cur = None; have_new = in_hunk = False; continue
        if line.startswith( "--- " ) and not in_hunk:
            old = line[4:].strip(); old = None if old == "/dev/null" else re.sub( r'^a/', "", old )
            cur = [ old, None, [] ]; have_new = False; continue
        if line.startswith( "+++ " ) and cur is not None and not have_new:
            new = line[4:].strip(); new = None if new == "/dev/null" else re.sub( r'^b/', "", new )
            cur[1] = new; have_new = True; out[new or cur[0]] = cur; continue
        if cur is not None and have_new:
            if line.startswith( "@@" ): in_hunk = True
            cur[2].append( line )
    return out

def side_matches( src, hunk_lines, side="old" ):
    # side "old": every ' ' and '-' line equals SRC at its -a position (the base the diff was taken against);
    # side "new": every ' ' and '+' line at its +c position. One implementation for mine.applies, s4_fetch and fetch_pairs.
    lines = ( src or "" ).split( "\n" ); pos = 0
    for line in hunk_lines:
        m = HUNK.match( line )
        if m: pos = int( m.group( 1 if side == "old" else 3 ) ) - 1; continue
        if line.startswith( "\\" ) or line.startswith( "+" if side == "old" else "-" ): continue
        body = line[1:] if line[:1] in ( " ", "-", "+" ) else line
        if pos < 0 or pos >= len( lines ) or lines[pos].rstrip( "\r" ) != body.rstrip( "\r" ): return False
        pos += 1
    return True

def old_side_matches( src, hunk_lines ): return side_matches( src, hunk_lines, "old" )

def touched_old_lines( hunk_lines, mode ):
    # old-file line numbers that are removed, plus insertion points (the old line BEFORE which '+' lines go)
    removed, inserts = set(), set()
    old = 0
    for line in hunk_lines:
        m = HUNK.match( line )
        if m: old = int( m.group( 1 ) ); continue
        if line.startswith( "-" ): removed.add( old ); old += 1
        elif line.startswith( "+" ): inserts.add( old )        # inserted between old-1 and old
        elif line.startswith( "\\" ): pass
        else: old += 1
    return removed, inserts

def entities( src, depth_cap=1 ):
    # [(qualname, kind, start, end)] — top-level functions/classes and class methods; nested defs not listed
    try: tree = ast.parse( src )
    except ( SyntaxError, ValueError, RecursionError ): return None
    out = []
    def start_of( n ):
        return min( [ n.lineno ] + [ d.lineno for d in getattr( n, "decorator_list", [] ) ] )
    for n in tree.body:
        if isinstance( n, ( ast.FunctionDef, ast.AsyncFunctionDef ) ):
            out.append( ( n.name, "func", start_of( n ), n.end_lineno, n.lineno ) )
        elif isinstance( n, ast.ClassDef ):
            out.append( ( n.name, "class", start_of( n ), n.end_lineno, n.lineno ) )
            for b in n.body:
                if isinstance( b, ( ast.FunctionDef, ast.AsyncFunctionDef ) ):
                    out.append( ( n.name + "." + b.name, "method", start_of( b ), b.end_lineno, b.lineno ) )
    return out

def edited( src, removed, inserts, opts ):
    ents = entities( src )
    if ents is None: return None
    hits = []
    fns = [ e for e in ents if e[1] != "class" ]
    cls = [ e for e in ents if e[1] == "class" ]
    def lo( e ): return e[2] if opts.get( "decorators", True ) else e[4]
    for ln in sorted( removed ):
        h = [ e for e in fns if lo( e ) <= ln <= e[3] ]
        if h: hits.append( h[-1][0] ); continue
        if opts.get( "class_body" ):
            c = [ e for e in cls if lo( e ) <= ln <= e[3] ]
            if c: hits.append( c[-1][0] )
    for ln in sorted( inserts ):
        # inserted before old line ln: strictly inside a span means lo < ln <= end (insert after line ln-1 >= lo)
        rule = opts.get( "insert", "inside" )
        if rule == "inside":   h = [ e for e in fns if lo( e ) < ln <= e[3] ]
        elif rule == "touch":  h = [ e for e in fns if lo( e ) <= ln <= e[3] + 1 ]
        else: h = []
        if h: hits.append( h[-1][0] ); continue
        if opts.get( "class_body" ):
            c = [ e for e in cls if lo( e ) < ln <= e[3] ]
            if c: hits.append( c[-1][0] )
    seen, out = set(), []
    for h in hits:
        if h not in seen: seen.add( h ); out.append( h )
    return out

def gold( patch, read_old, read_new, opts=None ):
    # read_old(path)/read_new(path) -> str or None.  Returns (edit_functions, added_functions, nonparse_files)
    opts = opts or {}
    ef, af, bad = [], [], []
    for path, ( oldp, newp, hl ) in split_patch( patch ).items():
        if not path.endswith( ".py" ): continue
        removed, inserts = touched_old_lines( hl, opts )
        old_src = read_old( oldp ) if oldp else None
        new_src = read_new( newp ) if newp else None
        if old_src is not None:
            e = edited( old_src, removed, inserts, opts )
            if e is None: bad.append( path )
            else: ef += [ f"{path}:{q}" for q in e ]
        if new_src is not None:
            ne = entities( new_src ); oe = entities( old_src ) if old_src is not None else []
            if ne is not None and oe is not None:
                on = { e[0] for e in oe }
                af += [ f"{path}:{e[0]}" for e in ne if e[1] != "class" and e[0] not in on ]
    return ef, af, bad

def apply_hunks( old_src, hunk_lines ):
    # reconstruct the NEW file from the OLD one and its unified-diff hunks (None if the hunks do not apply)
    old = ( old_src or "" ).split( "\n" )
    out, pos = [], 0
    for line in hunk_lines:
        m = HUNK.match( line )
        if m:
            start = int( m.group( 1 ) ) - ( 0 if m.group( 2 ) == "0" else 1 )
            if start < pos: return None
            out += old[pos:start]; pos = start; continue
        if line.startswith( "-" ): pos += 1
        elif line.startswith( "+" ): out.append( line[1:] )
        elif line.startswith( "\\" ): pass
        else: out.append( old[pos] if pos < len( old ) else line[1:] ); pos += 1
    out += old[pos:]
    return "\n".join( out )

def _norm_code( code, how ):
    if how == "ast":
        try: return ast.dump( ast.parse( code.strip() if code.startswith( ( " ", "\t" ) ) else code ), include_attributes=False )
        except SyntaxError: pass
        import textwrap
        try: return ast.dump( ast.parse( textwrap.dedent( code ) ), include_attributes=False )
        except SyntaxError: return code
    if how == "nocomment":
        out = []
        for l in code.split( "\n" ):
            s = l.strip()
            if not s or s.startswith( "#" ): continue
            out.append( l.rstrip() )
        return "\n".join( out )
    return code

def entity_code( src ):
    # {qualname: code} for depth<=1 functions/methods (nested defs fold into the parent's code)
    try: tree = ast.parse( src )
    except ( SyntaxError, ValueError, RecursionError ): return None
    out = {}
    lines = src.split( "\n" )
    def seg( n, deco ):
        lo = min( [ n.lineno ] + [ d.lineno for d in n.decorator_list ] ) if deco else n.lineno
        return "\n".join( lines[lo - 1:n.end_lineno] )
    for n in tree.body:                        # same-name defs (property getter/setter, overloads) are concatenated
        if isinstance( n, ( ast.FunctionDef, ast.AsyncFunctionDef ) ): out.setdefault( n.name, [] ).append( n )
        elif isinstance( n, ast.ClassDef ):
            for b in n.body:
                if isinstance( b, ( ast.FunctionDef, ast.AsyncFunctionDef ) ): out.setdefault( n.name + "." + b.name, [] ).append( b )
    return { k: ( "\n".join( seg( v, True ) for v in vs ), "\n".join( seg( v, False ) for v in vs ) ) for k, vs in out.items() }

def gold_by_compare( patch, read_old, read_new, how="nocomment", deco=True, deleted=True ):
    ef, af, bad = [], [], []
    for path, ( oldp, newp, hl ) in split_patch( patch ).items():
        if not path.endswith( ".py" ): continue
        o = entity_code( read_old( oldp ) ) if oldp and read_old( oldp ) is not None else ( {} if not oldp else None )
        n = entity_code( read_new( newp ) ) if newp and read_new( newp ) is not None else ( {} if not newp else None )
        if o is None or n is None: bad.append( path ); continue
        i = 0 if deco else 1
        for k in o:
            if k in n:
                if _norm_code( o[k][i], how ) != _norm_code( n[k][i], how ): ef.append( f"{path}:{k}" )
            elif deleted: ef.append( f"{path}:{k}" )
        af += [ f"{path}:{k}" for k in n if k not in o ]
    return ef, af, bad
