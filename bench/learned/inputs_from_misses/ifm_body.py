#!/usr/bin/env python3
# ifm_body.py — the body signals of bench/learned/INPUTS_FROM_MISSES.md: inputs that read the block rows' source (ifm_fetch.py's
# files), where ifm_signals.py reads names and paths only. Computed for the stage-2 block's rows; nothing is learned.
#   body_signals( inst, texts, iss ) -> { name: [ value per block row ] }
# A row's body is found from the text alone, by one rule for every row (no other row's line and no gold span's end is read, so a row
# of a top-5 file and a row of any other file get the same kind of extent): from the row's line down to the first later non-blank line
# indented no deeper than it; that line is taken too when it closes the body ("}" or "end"); a line that opens or continues one
# ("{", ")", "]", "#") does not stop it. 120 lines at most.
#   body_loose   LOOSENAME    of the issue words the body spells, exactly or loosely (inflection, prefix, joined or split words;
#                             ifm_signals' loose rule), the weighted share it spells ONLY loosely; a word weighs
#                             ln(1 + rows / rows matching it); 0 when the body spells none
#   body_prose   QUERY NOISE  of the issue words the body contains, the weighted share that the issue's prose contains (the rest
#                             appear only in its code fences, quotes, tables, log and trace lines); 0.5 when the body contains none
#   guardmatch   PLATFORM     ifm_signals' platmatch with the row's platforms read from its path AND from the conditional-compilation
#                             lines that govern it: the open #if/#ifdef/#elif conditions at its line (C family, C#), a #[cfg(...)] or
#                             @available within 3 lines above it, a build-constraint line in the file's first 15 lines, and any such
#                             line inside the body. A line that negates (#ifndef, !defined, not(, !=) is skipped; #else drops its #if.
import re, math, collections
import ifm_signals as S

SIGS = ( "body_loose", "body_prose", "guardmatch" )
CAP = 120
COND = re.compile( r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$" )
GUARDLINE = re.compile( r"#\s*(if|ifdef|elif)\b|#!?\[cfg|cfg!?\(|@available|#available|go:build|\+build|sys\.platform|os\.name|process\.platform|runtime\.GOOS"
                        r"|RuntimeInformation|OperatingSystem\.Is|Platform\.OS|TARGET_OS|Platform\.is" )
NEG = re.compile( r"ifndef|!\s*defined|not\s*\(|!=|!\s*\w" )
MACRO = { "_win32": "win", "_win64": "win", "__apple__": "mac", "__linux__": "linux", "__android__": "android", "__freebsd__": "bsd",
          "__emscripten__": "wasm", "__aarch64__": "arm", "__arm__": "arm", "__x86_64__": "x86", "_msc_ver": "win", "__mingw32__": "win" }

def guard_groups( line ):
    if NEG.search( line ): return set()
    low = line.lower(); out = { g for m, g in MACRO.items() if m in low }
    return out | { S.PLAT[w] for w in S.plat_words( line ) }

def open_conditions( lines ):
    """per line (0-based), the platform groups of the #if conditions open there"""
    stack, out = [], []
    for l in lines:
        m = COND.match( l )
        if m:
            d = m.group( 1 )
            if d in ( "if", "ifdef", "ifndef" ): stack.append( guard_groups( l ) )
            elif d == "elif" and stack: stack[-1] = guard_groups( l )
            elif d == "else" and stack: stack[-1] = set()
            elif d == "endif" and stack: stack.pop()
        out.append( set().union( *stack ) if stack else set() )
    return out

def extent( L, l ):
    """the body lines of the row at 1-based line l"""
    if not 0 < l <= len( L ): return []
    ind = lambda x: len( x ) - len( x.lstrip() )
    i0 = ind( L[l - 1] ); out = [ L[l - 1] ]
    for x in L[l: l - 1 + CAP]:
        st = x.strip()
        if st and ind( x ) <= i0:
            if st.startswith( ( "}", "end" ) ): out.append( x ); break
            if not st.startswith( ( "{", ")", "]", "#" ) ): break
        out.append( x )
    return out

def body_signals( inst, texts, iss ):
    key = inst["key"]; n = len( key )
    lines = { p: t.split( "\n" ) for p, t in texts.items() }; conds = {}
    toks, bodies = [], []
    for p, l, _ in key:
        b = extent( lines.get( p, [] ), l )
        bodies.append( b ); toks.append( [ t for t in S.subtoks( "\n".join( b ) ) if S.good( t ) ] )
    # body_loose, body_prose
    hits = []
    for T in toks:
        ex = set( T ) & iss.all.E; lo = set()
        for t in set( T ):
            for u in iss.all.like( t ):
                if u not in ex: lo.add( u )
            if t in iss.joined and t not in ex: lo.add( t )
        for a, b in zip( T, T[1:] ):
            if a + b in iss.all.E and a + b not in ex: lo.add( a + b )
        hits.append( ( ex, lo ) )
    df = collections.Counter( w for ex, lo in hits for w in ex | lo )
    w = { t: math.log( 1 + n / c ) for t, c in df.items() }
    out = { "body_loose": [], "body_prose": [], "guardmatch": [] }
    for ex, lo in hits:
        tot = sum( w[t] for t in ex ); lm = sum( w[t] for t in lo )
        out["body_loose"].append( lm / ( lm + tot ) if lm + tot > 0 else 0.0 )
        out["body_prose"].append( sum( w[t] for t in ex if t in iss.prose ) / tot if tot > 0 else 0.5 )
    # guardmatch
    for k, ( p, l, _ ) in enumerate( key ):
        L = lines.get( p, [] )
        if p not in conds: conds[p] = ( open_conditions( L ), set().union( *[ guard_groups( x ) for x in L[:15] if re.search( r"go:build|\+build|#!\[cfg", x ) ] ) if L else set() )
        oc, top15 = conds[p]
        g = set( top15 ) | ( oc[l - 1] if 0 < l <= len( oc ) else set() )
        for x in L[max( 0, l - 4 ): l - 1] + bodies[k]:
            if GUARDLINE.search( x ): g |= guard_groups( x )
        plat = S.parts( inst, ( 0, p, "", "", "", 0, l ) )[3] | g
        out["guardmatch"].append( 0.0 if not plat or not iss.plat else ( 1.0 if plat & iss.plat else -1.0 ) )
    return out
