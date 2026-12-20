#!/usr/bin/env python3
# ifm_signals.py — the six candidate ranking inputs of bench/learned/INPUTS_FROM_MISSES.md, each computed from the issue text and the
# candidate rows' own path, name, id and kind (an ext row of the combined re-dump). No source file is read and nothing is learned: the
# only statistics are document frequencies over the candidate rows of the same answer.
#   signals( inst, cand ) -> { name: [ value per candidate ] }      cand = ext indices (the first 200 rows of the final order)
# The six, and the miss cluster each one comes from:
#   qualcover    QUALIFIER   the share of the row's qualifier (enclosing scope, file stem, last two directories; minus its own leaf
#                            name) that the issue spells, loosely matched, weighted by how rare each word is among the candidates
#   seqrun       SEQMATCH    the longest run of consecutive issue words that is also a consecutive run of the row's
#                            directory/file/scope/name words (2..4 words, loosely matched), over 4
#   loose_gain   LOOSENAME   the share of the row's name and qualifier words the issue spells only loosely (inflection, prefix; for
#                            name words also joined or split words): loose cover minus exact cover
#   platmatch    PLATFORM    +1 when the row's path names a platform the issue names, -1 when both name platforms and none is shared
#   prose_share  QUERY NOISE of the row's name and qualifier words that the issue contains, the share found in its prose (outside code
#                            fences, quotes, tables, log and trace lines); 0.5 when the issue contains none
#   title_cover  QUERY NOISE the share of the row's name and qualifier words spelled (loosely) in the issue's first line
# "Loosely": equal; or one is a prefix of the other, the shorter at least 4 letters and at least half the longer; or they share a
# prefix of at least 5 letters that is at least 60% of the longer.
import re, math, collections

SIGS = ( "qualcover", "seqrun", "loose_gain", "platmatch", "prose_share", "title_cover" )
WORD = re.compile( r"[A-Za-z0-9_]+" )
CAMEL = re.compile( r"[A-Z]+(?=[A-Z][a-z])|[A-Z]?[a-z]+|[A-Z]+|[0-9]+" )
BREAK = re.compile( r"\n|[.,;:!?)\]}\"]\s|\s[(\[{\"]" )
COMMENT = re.compile( r"<!--.*?-->", re.S )
UNCHECKED = re.compile( r"^[^\S\n]*[-*][^\S\n]*\[[^\S\n]\].*$", re.M )   # line-local, as src/stage2title.h isUntickedBox
URL = re.compile( r"https?://\S+" )
LOGLINE = re.compile( r"^\s*(at |File \"|Traceback|Caused by|\d{4}-\d\d-\d\d|\d\d:\d\d:\d\d|\[\d|#\d+\s|[A-Za-z_.]+(Error|Exception)\b|[\w./\\-]+:\d+|[{}\[\]\"|>])" )
PLAT = { "windows": "win", "win32": "win", "win64": "win", "msvc": "win", "mingw": "win", "winapi": "win", "win": "win",
         "linux": "linux", "ubuntu": "linux", "debian": "linux", "fedora": "linux", "wayland": "linux", "x11": "linux",
         "macos": "mac", "darwin": "mac", "osx": "mac", "mac": "mac", "cocoa": "mac", "appkit": "mac",
         "ios": "ios", "iphone": "ios", "ipad": "ios", "uikit": "ios", "android": "android",
         "freebsd": "bsd", "openbsd": "bsd", "netbsd": "bsd", "bsd": "bsd", "wasm": "wasm", "emscripten": "wasm", "wasi": "wasm",
         "arm": "arm", "arm64": "arm", "aarch64": "arm", "neon": "arm",
         "x86": "x86", "x64": "x86", "amd64": "x86", "x86_64": "x86", "avx": "x86", "avx2": "x86", "sse": "x86" }
PLAT_EXT = { "swift": ( "ios", "mac" ), "m": ( "ios", "mac" ), "mm": ( "ios", "mac" ) }

def subtoks( s ):
    return [ t.lower() for w in WORD.findall( s ) for p in w.split( "_" ) for t in CAMEL.findall( p ) ]

def good( t ): return len( t ) >= 2 and not t.isdigit()

def loose_eq( a, b ):
    if a == b: return True
    lo, hi = ( len( a ), len( b ) ) if len( a ) <= len( b ) else ( len( b ), len( a ) )
    if lo < 4: return False
    c = 0
    while c < lo and a[c] == b[c]: c += 1
    return ( c == lo and 2 * lo >= hi ) or ( c >= 5 and c >= 0.6 * hi )

class Loose:
    """a bag of words with exact and loose membership"""
    def __init__( self, toks ):
        self.E = set( toks ); self.pre = collections.defaultdict( list ); self._c = {}
        for t in self.E:
            if len( t ) >= 4: self.pre[t[:4]].append( t )
    def like( self, t ):
        """the bag's words loosely equal to t"""
        r = self._c.get( t )
        if r is None:
            r = [ u for u in self.pre.get( t[:4], () ) if loose_eq( t, u ) ] if len( t ) >= 4 else []
            if t in self.E and t not in r: r.append( t )
            self._c[t] = r
        return r
    def has( self, t ): return bool( self.like( t ) )

def plat_words( text ):
    out = set()
    for w in re.findall( r"[A-Za-z0-9_]+", text ):
        lw = w.lower()
        for p in [ lw ] + lw.split( "_" ) + subtoks( w ):
            if p in PLAT: out.add( p )
    return out

class Issue:
    def __init__( self, text ):
        clean = UNCHECKED.sub( "", COMMENT.sub( " ", text ) )
        self.title = clean.strip().split( "\n", 1 )[0]
        prose, fence = [], False
        for n, line in enumerate( clean.split( "\n" ) ):
            if line.strip().startswith( "```" ): fence = not fence; continue
            if fence: continue
            if n and ( LOGLINE.match( line ) or ( len( line ) >= 20 and sum( ch.isalpha() or ch == " " for ch in line ) < 0.6 * len( line ) ) ): continue
            prose.append( URL.sub( " ", line ) )
        seq, pos, p, end = [], collections.defaultdict( list ), 0, 0
        for m in WORD.finditer( clean ):
            if seq and BREAK.search( clean[end:m.start()] ): p += 1
            for t in subtoks( m.group() ):
                if good( t ): seq.append( ( p, t ) ); pos[t].append( p ); p += 1
            end = m.end()
        self.pos = pos
        self.all = Loose( pos )
        self.joined = { a[1] + b[1] for a, b in zip( seq, seq[1:] ) if b[0] == a[0] + 1 }
        self.prose = { t for t in subtoks( "\n".join( prose ) ) if good( t ) }
        self.head = Loose( [ t for t in subtoks( self.title ) if good( t ) ] )
        self.plat = { PLAT[w] for w in plat_words( clean ) if w != "win" }

def parts( inst, x ):
    """(leaf words, qualifier word set, ordered directory/file/scope/name words, platform groups) of an ext row"""
    path = x[1]; segs = path.split( "/" ); dirs, fname = segs[:-1], segs[-1]
    stem, _, ext = fname.rpartition( "." ) if "." in fname else ( fname, "", "" )
    import ifm_data as D     # here, not at the top: ifm_title.py (and test/stage2titlecheck.sh) import this file without numpy
    q = re.split( r"\.|::", D.qual( path, x[3], x[2] if inst["set"].startswith( "lb_" ) else x[3] ) )
    leaf = [ t for t in subtoks( q[-1] ) if good( t ) ]
    scope = [ t for s in q[:-1] for t in subtoks( s ) if good( t ) ]
    st = [ t for t in subtoks( stem ) if good( t ) ]
    dt = [ t for d in dirs[-2:] for t in subtoks( d ) if good( t ) ]
    order = [ t for t in subtoks( dirs[-1] if dirs else "" ) if good( t ) ] + st + scope + leaf
    order = [ t for n, t in enumerate( order ) if n == 0 or t != order[n - 1] ]
    plat = { PLAT[w] for w in plat_words( "/".join( dirs ) + "/" + stem ) } | set( PLAT_EXT.get( ext.lower(), () ) )
    return leaf, ( set( scope ) | set( st ) | set( dt ) ) - set( leaf ), order, plat

def idf( bags ):
    n = len( bags ); df = collections.Counter( t for b in bags for t in set( b ) )
    return { t: math.log( n / c ) for t, c in df.items() }

def share( bag, w, hit ):
    tot = sum( w[t] for t in bag )
    return sum( w[t] for t in bag if hit( t ) ) / tot if tot > 0 else 0.0

def run_len( order, iss ):
    """the longest run of consecutive issue positions matched, in order, by consecutive words of the row"""
    best, prev = 0, {}
    for t in order:
        cur = {}
        for u in iss.all.like( t ):
            for p in iss.pos[u]:
                v = prev.get( p - 1, 0 ) + 1
                if v > cur.get( p, 0 ): cur[p] = v
        if cur: best = max( best, max( cur.values() ) )
        prev = cur
    return best

def signals( inst, cand ):
    iss = inst.get( "_iss" )
    if iss is None: iss = inst["_iss"] = Issue( inst["task"] )
    P = [ parts( inst, inst["ext"][j] ) for j in cand ]
    wq = idf( [ p[1] for p in P ] ); wl = idf( [ p[0] for p in P ] ); wt = idf( [ set( p[0] ) | p[1] for p in P ] )
    out = { s: [] for s in SIGS }
    for leaf, qual, order, plat in P:
        out["qualcover"].append( share( qual, wq, iss.all.has ) )
        r = run_len( order, iss )
        out["seqrun"].append( min( r, 4 ) / 4.0 if r >= 2 else 0.0 )
        def joined( n ):
            t = leaf[n]
            return t in iss.joined or ( n + 1 < len( leaf ) and t + leaf[n + 1] in iss.all.E ) or ( n > 0 and leaf[n - 1] + t in iss.all.E )
        bag = set( leaf ) | qual; tot = sum( wt[t] for t in bag )
        lo = { t for t in bag if iss.all.has( t ) } | { t for n, t in enumerate( leaf ) if joined( n ) }
        out["loose_gain"].append( sum( wt[t] for t in lo if t not in iss.all.E ) / tot if tot > 0 else 0.0 )
        out["platmatch"].append( 0.0 if not plat or not iss.plat else ( 1.0 if plat & iss.plat else -1.0 ) )
        hit = sum( wt[t] for t in bag if t in iss.all.E )
        out["prose_share"].append( sum( wt[t] for t in bag if t in iss.prose ) / hit if hit > 0 else 0.5 )
        out["title_cover"].append( share( bag, wt, iss.head.has ) )
    return out

if __name__ == "__main__":
    import sys
    iss = Issue( sys.stdin.read() )
    print( "title:", iss.title ); print( "platforms:", sorted( iss.plat ) ); print( "prose words:", len( iss.prose ), "of", len( iss.all.E ) )
