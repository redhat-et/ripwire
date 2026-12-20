#!/usr/bin/env python3
# pool_feats.py — candidate stage-2 feature columns beyond kStage2FeatNames, computed OFFLINE from what a dump row carries (path, line,
# kind, name, the 22 signals) plus the issue text. Every column is a function of the neighbourhood and the path alone, so the C++ port
# computes the very same number from Stage2Set (no index-wide count, no second parser). One function per column; `columns()` stacks them.
#
#   fam_*            the row's language family by its file extension (one-hot; .h counts as C)
#   kind_method kind_fn   the row's kind tag
#   is_test          filter.h pathTierOf == TestOrBench (a test path, or a bench/fixture/testdata directory)
#   is_docs          the noise-tier docs rule (fornoisetier.h): a TOP-LEVEL docs/ doc/ demos/ demo/ examples/ example/ stories/ storybook/
#                    __stories__/ directory or a *.stories.* file, unless the task speaks of a docs cue word (the 90% cover cap is not mirrored)
#   is_vendored_path a third-party directory by NAME (vendor/, third_party/, node_modules/, ...): the production vendored tier finds these by
#                    copyright holder, which a dump does not carry, so this is a path proxy of it
#   twin_files       ln(1 + other files of the neighbourhood holding a row of the same leaf name)
#   twin_otherdir    1 when one of them is in another directory (the same name in another package)
#   twin_bigger      1 when one of them has a larger body (sizebucket): this row may be a declaration whose definition is elsewhere
#   decl_def_elsewhere  a C-family HEADER row of at most 1 body line-bucket whose leaf name a non-header C-family row of the neighbourhood
#                    defines with a larger body (is_decl_only_with_def_elsewhere)
#   file_twin_share  the share of the row's file's neighbourhood rows whose leaf name another file of the neighbourhood also holds
#                    (an amalgamation restates many names of other files: its overlap ratio)
#   file_twin_files  ln(1 + distinct other files those names come from) (an amalgamation restates SEVERAL files)
#   nested           1 when the row starts inside another fn/method row of the neighbourhood (same file, that row's line < this line <= its
#                    last line): a closure / inner function. Gold is the OUTERMOST edited span, so a nested row is never gold.
#   n_inner          ln(1 + neighbourhood rows nested inside this fn/method row)
#   title_cover      src/stage2title.h's column (the 31st). The file aggregates (_fagg) read it from the dump itself when the instance names
#                    its columns and they hold title_cover (redump_data.py, a v3 redump); else, and for this column, from
#                    bench/learned/inputs_from_misses/ifm_title.py's side files
#                    $IFM_WORK/title_cover_side_{tune,devA}.tsv.gz, joined on (set, iid, path, line, name); a key repeated within an answer
#                    takes the side file's values in block order. nan (a block row the dump's ext never listed, or no side row) is a MISSING
#                    value: lambdamart.make_bins leaves it out of the cuts and every split sends it right, as the walk does.
#                    Spans: Symbol::loc (last line = line + loc - 1). Offline they come from pool_spans.py (ripwire's own LTR dump loc for the
#                    mined languages, where the row is in that dump's pool; Python's ast at the base commit); a row with no known span
#                    is never an outer row, so these columns are floors offline and exact in the binary.
import os, re, pickle, bisect
import numpy as np
from pool_data import WORK
_SPANS = {}
def spans_of( inst ):
    if "spans" in inst: return inst["spans"]   # a loader that carries its own (bench/ltr/pooled/redump_data.py)
    tags = ( "python_tune", "python_dev" ) if inst["lang"] == "python" else ( inst["lang"], )
    for t in tags:
        if t not in _SPANS:
            p = os.path.join( WORK, f"spans_{t}.pkl" )
            _SPANS[t] = pickle.load( open( p, "rb" ) ) if os.path.exists( p ) else {}
    for t in tags:
        if inst["iid"] in _SPANS[t]: return _SPANS[t][inst["iid"]]
    return {}
FNK = ( "fn", "method" )

_TITLE = {}                          # set -> {iid: {(path, line, name): [title_cover in block order]}}, one set at a time
TITLE_MISS = { "nan": 0, "rows": 0 }  # rows read as missing (nan in the side file, or no side row), and all rows read
def _title_set( s ):
    if s not in _TITLE:
        import gzip
        d = os.environ.get( "IFM_WORK" )
        if not d: raise SystemExit( "pool_feats.py: title_cover needs IFM_WORK (the directory of title_cover_side_{tune,devA}.tsv.gz)" )
        _TITLE.clear()
        t = {}
        for split in ( "tune", "devA" ):
            for line in gzip.open( os.path.join( d, f"title_cover_side_{split}.tsv.gz" ), "rt" ):
                if line.startswith( s + "\t" ):
                    st, iid, p, ln, nm, v = line.rstrip( "\n" ).split( "\t" )
                    t.setdefault( iid, {} ).setdefault( ( p, int( ln ), nm ), [] ).append( float( v ) )
        _TITLE[s] = t
    return _TITLE[s]

def _title_cover( inst ):
    side = _title_set( inst["set"] ).get( inst["iid"], {} )
    used = {}
    out = []
    for k in inst["key"]:
        vs = side.get( k, () ); n = used.get( k, 0 ); used[k] = n + 1
        v = vs[n] if n < len( vs ) else float( "nan" )
        TITLE_MISS["rows"] += 1; TITLE_MISS["nan"] += v != v
        out.append( v )
    return np.array( out )

def clear_side():
    """drop what this module loaded from disk for one language (the spans, the title side rows)"""
    _SPANS.clear(); _TITLE.clear()

FAM = ( "py", "c", "java", "cs", "go", "rust", "js", "ts", "ruby" )
EXT_FAM = { "py": "py", "pyi": "py", "c": "c", "h": "c", "cc": "c", "cpp": "c", "cxx": "c", "hpp": "c", "hh": "c", "hxx": "c", "ipp": "c",
            "inl": "c", "tpp": "c", "cu": "c", "cuh": "c", "m": "c", "mm": "c", "java": "java", "kt": "java", "scala": "java", "groovy": "java",
            "cs": "cs", "go": "go", "rs": "rust", "js": "js", "jsx": "js", "mjs": "js", "cjs": "js", "ts": "ts", "tsx": "ts", "mts": "ts",
            "cts": "ts", "rb": "ruby" }
C_HEADER = { "h", "hh", "hpp", "hxx" }
DOCS_DIRS = ( "docs/", "doc/", "demos/", "demo/", "examples/", "example/", "stories/", "storybook/", "__stories__/" )
DOCS_CUES = { "doc", "docs", "documentation", "demo", "demos", "example", "examples", "storybook", "story", "stories" }
VENDOR_SEGS = ( "vendor/", "vendors/", "third_party/", "thirdparty/", "third-party/", "3rdparty/", "external/", "extern/", "deps/",
                "node_modules/", "bower_components/" )

def ext_of( p ):
    b = p.rsplit( "/", 1 )[-1]
    return b.rsplit( ".", 1 )[-1].lower() if "." in b else ""

def has_dir_segment( p, seg ):
    pos = p.find( seg )
    while pos != -1:
        if pos == 0 or p[pos - 1] == "/": return True
        pos = p.find( seg, pos + 1 )
    return False

def is_test_path( p ):   # filter.h isTestPath
    if any( has_dir_segment( p, s ) for s in ( "test/", "tests/", "__tests__/" ) ): return True
    fn = p.rsplit( "/", 1 )[-1]
    if fn.startswith( "test_" ): return True
    fl = fn.lower()
    if fl.endswith( ( ".sh", ".bash", ".zsh", ".ps1", ".bat" ) ) and ( fn.startswith( "test-" ) or "-test." in fn ): return True
    if ".e2e-spec." in fn or ".perf-spec." in fn: return True
    return any( m in fn for m in ( "_test.", ".test.", "_spec.", ".spec." ) )

def is_test_or_bench( p ):   # filter.h pathTierOf == TestOrBench (prose extensions never reach a stage-2 body row)
    return is_test_path( p ) or any( has_dir_segment( p, s ) for s in ( "bench/", "benches/", "fixture/", "fixtures/", "testdata/" ) )

def leaf( name ):   # forstage2learn.h leafName
    k = max( name.rfind( "." ), name.rfind( ":" ) )
    return name if k < 0 else name[k + 1:]

WORD = re.compile( r"[a-z0-9]+" )
def task_has_docs_cue( task ):
    return any( w in DOCS_CUES for w in WORD.findall( task.lower() ) )

def _cache( inst ):
    c = inst.get( "_fc" )
    if c is not None: return c
    X, key, kind = inst["X"], inst["key"], inst["kind"]
    n = len( key )
    paths = [ k[0] for k in key ]
    leaves = [ leaf( k[2] ) for k in key ]
    fi = { p: j for j, p in enumerate( sorted( set( paths ) ) ) }
    files_of = {}
    for r in range( n ): files_of.setdefault( leaves[r], set() ).add( paths[r] )
    sb = X[:, 4]   # sizebucket
    best = {}      # leaf -> {path: max sizebucket}
    for r in range( n ):
        d = best.setdefault( leaves[r], {} ); d[paths[r]] = max( d.get( paths[r], -1 ), float( sb[r] ) )
    c = dict( paths=paths, leaves=leaves, files_of=files_of, best=best, sb=sb, kind=kind, cue=task_has_docs_cue( inst.get( "task", "" ) ) )
    # per file: twin share and twin source files
    rows_of_file = {}
    for r in range( n ): rows_of_file.setdefault( paths[r], [] ).append( r )
    fshare, ffiles = {}, {}
    for p, rs in rows_of_file.items():
        tw = [ r for r in rs if len( files_of[leaves[r]] ) > 1 ]
        fshare[p] = len( tw ) / len( rs )
        ffiles[p] = len( set().union( *[ files_of[leaves[r]] for r in tw ] ) - { p } ) if tw else 0
    c["fshare"], c["ffiles"] = fshare, ffiles
    # nesting over the neighbourhood's fn/method rows with a known span
    sp = spans_of( inst )
    outers = {}
    for r in range( n ):
        e = sp.get( ( paths[r], key[r][1] ) )
        if kind[r] in FNK and e is not None and e > key[r][1]: outers.setdefault( paths[r], [] ).append( ( key[r][1], e ) )
    nested = np.zeros( n ); inner = np.zeros( n )
    for r in range( n ):
        l = key[r][1]
        for ( a, e ) in outers.get( paths[r], () ):
            if a < l <= e: nested[r] = 1.0
    lines_of = {}
    for r in range( n ): lines_of.setdefault( paths[r], [] ).append( key[r][1] )
    for v in lines_of.values(): v.sort()
    for r in range( n ):
        e = sp.get( ( paths[r], key[r][1] ) )
        if kind[r] in FNK and e is not None and e > key[r][1]:
            a, ls = key[r][1], lines_of[paths[r]]
            inner[r] = np.log1p( bisect.bisect_right( ls, e ) - bisect.bisect_right( ls, a ) )   # rows with a < line <= e
    c["nested"], c["inner"] = nested, inner
    # size_log: ln(1 + Symbol::loc) where the span is known; elsewhere the size bucket's midpoint, (sb + 0.5) * ln 2 (sizebucket is
    # min(6, floor(log2(1 + body lines))), so the bucket alone cannot tell a 63-line function from a 600-line one)
    size = np.array( [ ( 0.5 + float( c["sb"][r] ) ) * np.log( 2.0 ) for r in range( n ) ] )
    known = 0
    for r in range( n ):
        e = sp.get( ( paths[r], key[r][1] ) )
        if e is not None and e >= key[r][1]: size[r] = np.log1p( e - key[r][1] + 1 ); known += 1
    c["size"], c["size_known"] = size, known
    inst["_fc"] = c
    return c

def _fam( f ):
    return lambda inst: np.array( [ 1.0 if EXT_FAM.get( ext_of( k[0] ) ) == f else 0.0 for k in inst["key"] ] )

def _twin_files( inst ):
    c = _cache( inst )
    return np.array( [ np.log1p( len( c["files_of"][l] ) - 1 ) for l in c["leaves"] ] )

def _twin_otherdir( inst ):
    c = _cache( inst )
    return np.array( [ 1.0 if any( os.path.dirname( q ) != os.path.dirname( p ) for q in c["files_of"][l] ) else 0.0
                       for p, l in zip( c["paths"], c["leaves"] ) ] )

def _twin_bigger( inst ):
    c = _cache( inst )
    return np.array( [ 1.0 if any( q != p and v > s for q, v in c["best"][l].items() ) else 0.0
                       for p, l, s in zip( c["paths"], c["leaves"], c["sb"] ) ] )

def _decl_def_elsewhere( inst ):
    c = _cache( inst )
    out = []
    for p, l, s in zip( c["paths"], c["leaves"], c["sb"] ):
        if ext_of( p ) not in C_HEADER or s > 1: out.append( 0.0 ); continue
        out.append( 1.0 if any( q != p and v > s and EXT_FAM.get( ext_of( q ) ) == "c" and ext_of( q ) not in C_HEADER
                                for q, v in c["best"][l].items() ) else 0.0 )
    return np.array( out )

FILE_EVIDENCE = ( "body_rel", "cover_rel", "name_in_task" )   # the dump columns a file aggregate reads (kStage2FeatNames names)
S2NAMES = ( "neglogplace", "place", "filerank", "infilerank", "sizebucket", "hasbody", "body", "body_rel", "cover", "cover_rel", "cover_sqrt",
            "cover_sqrt_rel", "cover_band", "share", "exclusive", "name_in_task" )   # kStage2FeatNames' leading columns, in dump order
def _fagg( inst ):
    """per-row FILE aggregates over the neighbourhood, from the row's own dump columns grouped by path (block order): a row-wise table
    cannot see the other rows of its file, so the file's best evidence is new information to it. The C++ port reads the same feature
    values (float32) and groups by fileId."""
    c = inst.get( "_fa" )
    if c is not None: return c
    # the dump's own column names when the loader carries them (redump_data.py: a v3 redump holds title_cover, the 31st); else the leading 16
    X, key, nm = inst["X"], inst["key"], tuple( inst.get( "names" ) or S2NAMES )
    col = { n: X[:, nm.index( n )].astype( np.float64 ) for n in FILE_EVIDENCE }
    tc = X[:, nm.index( "title_cover" )].astype( np.float64 ) if "title_cover" in nm else _title_cover( inst )
    files = {}
    for r, k in enumerate( key ): files.setdefault( k[0], [] ).append( r )
    best = {}
    for p, rs in files.items():
        t = [ tc[r] for r in rs if tc[r] == tc[r] ]
        best[p] = ( max( col["body_rel"][r] for r in rs ), max( col["cover_rel"][r] for r in rs ), max( t ) if t else 0.0,
                    max( col["name_in_task"][r] for r in rs ), len( rs ) )
    # the file's rank among the neighbourhood's files by its best cover_rel, then best body_rel (desc), path asc: 0 = the best-covered file
    order = sorted( best, key=lambda p: ( -best[p][1], -best[p][0], p ) )
    crank = { p: n for n, p in enumerate( order ) }
    torder = sorted( best, key=lambda p: ( -best[p][2], -best[p][1], p ) )
    trank = { p: n for n, p in enumerate( torder ) }
    c = dict( body_max=np.array( [ best[k[0]][0] for k in key ] ), cover_max=np.array( [ best[k[0]][1] for k in key ] ),
              title_max=np.array( [ best[k[0]][2] for k in key ] ), nit_any=np.array( [ best[k[0]][3] for k in key ] ),
              rows_log=np.array( [ np.log1p( best[k[0]][4] ) for k in key ] ), cover_rank=np.array( [ float( crank[k[0]] ) for k in key ] ),
              title_rank=np.array( [ float( trank[k[0]] ) for k in key ] ) )
    inst["_fa"] = c
    return c

def _fa_col( name ):
    def f( inst ):
        return _fagg( inst )[name]
    return f

def _is_docs( inst ):
    c = _cache( inst )
    def hit( p ):
        if any( p.startswith( d ) for d in DOCS_DIRS ): return True
        return ".stories." in p.rsplit( "/", 1 )[-1]
    return np.array( [ 0.0 if c["cue"] else ( 1.0 if hit( p ) else 0.0 ) for p in c["paths"] ] )

COLS = { f"fam_{f}": _fam( f ) for f in FAM }
COLS.update(
    kind_method=lambda inst: np.array( [ 1.0 if k == "method" else 0.0 for k in inst["kind"] ] ),
    kind_fn=lambda inst: np.array( [ 1.0 if k == "fn" else 0.0 for k in inst["kind"] ] ),
    is_test=lambda inst: np.array( [ 1.0 if is_test_or_bench( k[0] ) else 0.0 for k in inst["key"] ] ),
    is_docs=_is_docs,
    is_vendored_path=lambda inst: np.array( [ 1.0 if any( has_dir_segment( k[0], s ) for s in VENDOR_SEGS ) else 0.0 for k in inst["key"] ] ),
    twin_files=_twin_files, twin_otherdir=_twin_otherdir, twin_bigger=_twin_bigger, decl_def_elsewhere=_decl_def_elsewhere,
    file_twin_share=lambda inst: np.array( [ _cache( inst )["fshare"][p] for p in _cache( inst )["paths"] ] ),
    file_twin_files=lambda inst: np.array( [ np.log1p( _cache( inst )["ffiles"][p] ) for p in _cache( inst )["paths"] ] ),
    nested=lambda inst: _cache( inst )["nested"], n_inner=lambda inst: _cache( inst )["inner"], size_log=lambda inst: _cache( inst )["size"],
    title_cover=_title_cover )
GROUPS = dict( fam=[ f"fam_{f}" for f in FAM ], kind=[ "kind_method", "kind_fn" ], path=[ "is_test", "is_docs", "is_vendored_path" ],
               twin=[ "twin_files", "twin_otherdir", "twin_bigger", "decl_def_elsewhere", "file_twin_share", "file_twin_files" ],
               nest=[ "nested", "n_inner" ], size=[ "size_log" ] )
ALL = [ c for g in ( "fam", "kind", "path", "twin", "nest" ) for c in GROUPS[g] ]
# fagg: the file aggregates (lane 8, 2026-12-18; _fagg above). Not in ALL: refit with them as 7 extra columns, or the two ranks alone, they
# did not lift dev-A fn@1 (fa7 -0.26, fa2 +0.11 macro); the opt-in top-slot chooser (topfile.py) reads the same aggregates per file instead.
FAGG = ( "body_max", "cover_max", "title_max", "nit_any", "rows_log", "cover_rank", "title_rank" )
COLS.update( { f"file_{n}": _fa_col( n ) for n in FAGG } )
GROUPS["fagg"] = [ f"file_{n}" for n in FAGG ]

def expand( spec ):
    """'fam,twin,is_test' -> column names (a group name expands to its columns)"""
    out = []
    for s in spec.split( "," ):
        if not s: continue
        for c in ( GROUPS.get( s ) or ALL if s == "all" else GROUPS.get( s, [ s ] ) ):
            if c not in out: out.append( c )
    return out

def columns( inst, cols ):
    out = np.stack( [ COLS[c]( inst ) for c in cols ], axis=1 ).astype( np.float32 )
    inst.pop( "_fa", None )   # the file aggregates are built per call: a training instance keeps only its matrix
    return out
