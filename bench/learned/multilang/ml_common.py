#!/usr/bin/env python3
# ml_common.py — shared rules of the multi-language pair miner (ml_*.py): the languages, which paths are code / test / doc / config,
# the exclusion rule, the split rule, and the data root. GitHub access is pairs/ext/common.py's (the user's own `gh` login; no token is
# read, printed or stored). Stdlib only.
#
# Data root: LEARNED_MULTILANG, default <RIPWIRE_LEARNED_DATA>/multilang. Layout under it:
#   exclude/exclude_repos.txt (+ .sha256, sources.json)   the held-out union, lower-case owner/name, one per line
#   <lang>/repos.json                                      stage 1: the chosen repos and why the others were not
#   <lang>/cands.jsonl, <lang>/repos_done.txt              stage 2: GraphQL candidates per repo (resumable)
#   <lang>/pairs.jsonl                                     stage 3: one record per selected PR, with the diff (resumable)
#   <lang>/dump/<iid>.json, <lang>/feat/...                stage 4: gold from ripwire's own spans + the binary's feature dumps
#   <lang>/splits.json, <lang>/DATA_LOCK.json              stage 5
import os, re, sys, json, hashlib

HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "pairs", "ext" ) )   # common.py: gql / rest / rate budgets
sys.path.insert( 0, os.path.join( HERE, ".." ) )                   # learned_paths
import common as C                                                  # noqa: E402
import learned_paths as LP                                          # noqa: E402

ROOT = os.path.abspath( os.environ.get( "LEARNED_MULTILANG" ) or os.path.join( LP.ROOT, "multilang" ) )

# lang key -> GitHub primary-language name (search qualifier) and the file extensions of that family. A pair belongs to a language when
# its repo's primary language is that language and its non-test diff modifies at least one existing file with one of these extensions.
LANGS = {
    "java":   dict( gh="Java",       exts=( "java", ) ),
    "ts":     dict( gh="TypeScript", exts=( "ts", "tsx", "mts", "cts" ) ),
    "js":     dict( gh="JavaScript", exts=( "js", "jsx", "mjs", "cjs" ) ),
    "go":     dict( gh="Go",         exts=( "go", ) ),
    "rust":   dict( gh="Rust",       exts=( "rs", ) ),
    "c":      dict( gh="C",          exts=( "c", "h" ) ),
    "cpp":    dict( gh="C++",        exts=( "cpp", "cc", "cxx", "hpp", "hh", "hxx", "h", "ipp", "tpp", "inl" ) ),
    "csharp": dict( gh="C#",         exts=( "cs", ) ),
    "ruby":   dict( gh="Ruby",       exts=( "rb", ) ),
}
# every extension ripwire indexes as code (any language): a PR touching none of these outside tests is doc-only or config-only
CODE_EXTS = { "c", "h", "cc", "cpp", "cxx", "hpp", "hh", "hxx", "ipp", "tpp", "inl", "m", "mm", "java", "go", "rs", "js", "jsx", "mjs", "cjs",
              "ts", "tsx", "mts", "cts", "rb", "cs", "swift", "py", "sh", "bash", "cu", "cuh", "metal" }

def ext_of( path ):
    return os.path.splitext( path )[1][1:].lower()

# LocAgent's is_test_file (mine/entities.py) — a path word (split on space, '_', '/') starting with "test" — plus the other ecosystems'
# conventions it does not see: *.test.ts / *.spec.js, FooTest.java / FooTests.cs / FooIT.java, *_spec.rb, spec/, __tests__/, testdata/,
# fixtures/, e2e/, and a "Tests" project directory (Foo.Tests/). One rule for every language.
_TEST_DIR = re.compile( r"(^|/)(tests?|specs?|__tests__|__mocks__|testdata|test[-_]?data|testing|fixtures?|e2e|it|integration[-_]tests?)(/)", re.I )
_TEST_BASE = re.compile( r"(\.(test|spec|tests|specs)\.[a-z0-9]+$)|(_(test|spec)\.[a-z0-9]+$)", re.I )
_TEST_CAMEL = re.compile( r"(Test|Tests|IT|Spec|TestCase)\.(java|cs|kt|scala|groovy)$" )
_TEST_PROJ = re.compile( r"(^|/)[^/]*\.(Tests?|UnitTests?|IntegrationTests?|Specs?)(/)" )

def is_test_file( path ):
    if any( w.startswith( "test" ) for w in re.split( r" |_|\/", path.lower() ) ):
        return True
    b = path.rsplit( "/", 1 )[-1]
    return bool( _TEST_DIR.search( "/" + path ) or _TEST_BASE.search( b ) or _TEST_CAMEL.search( b ) or _TEST_PROJ.search( "/" + path ) )

def is_code_file( path ):
    return ext_of( path ) in CODE_EXTS and not is_test_file( path )

# ── exclusion ──
def load_exclude():
    """-> (full: set of lower-case owner/name, names: set of lower-case repo names) from exclude/exclude_repos.txt"""
    p = os.path.join( ROOT, "exclude", "exclude_repos.txt" )
    full = { l.strip() for l in open( p ) if l.strip() }
    return full, { r.split( "/", 1 )[1] for r in full }

def excluded( repo, full, names ):
    """f1_filter.py's rule: the repo itself, or the same repo NAME under any owner (forks and renames)"""
    r = repo.lower()
    if r in full: return "held-out repo"
    if r.split( "/", 1 )[1] in names: return "held-out repo name (fork/rename)"
    return None

# ── splits ──
SPLIT_SALT = "ripwire-ml-v1"

def split_of( repo ):
    """repo-disjoint: sha256(salt NUL lower(repo)) as a whole integer % 10 -> 0..5 tune, 6..7 devA, 8..9 devB"""
    v = int( hashlib.sha256( ( SPLIT_SALT + "\0" + repo.lower() ).encode() ).hexdigest(), 16 ) % 10
    return "tune" if v < 6 else ( "devA" if v < 8 else "devB" )

def iid_of( repo, pr ):
    return repo.replace( "/", "__" ) + "-" + str( pr )

def problem_statement( title, body ):
    """the tune/dev rows' rule (dev/build_rows.py): title + newline + body"""
    return ( title or "" ) + "\n" + ( body or "" )

TITLED = False   # set from title_rule( binary ) by a harness that runs one binary (redump.py)

def title_rule( binary ):
    """run_locbench.py's probe: True when BINARY's --help says --for reads the task's first line as its title"""
    import subprocess
    try:
        r = subprocess.run( [ binary, "--help=--for" ], capture_output=True, text=True, timeout=60 )
    except ( OSError, subprocess.TimeoutExpired ):
        return False
    return r.returncode == 0 and "THE FIRST LINE IS THE TITLE" in r.stdout

def query_of( ps, chars, titled=None ):
    """run_locbench.py's query, then the first CHARS characters. With TITLED (a binary with the title rule): the first line (the title)
    and the rest, each whitespace-collapsed, joined by one newline; the binary reads that newline as a space (docs/COMMANDS.md --for),
    so every ranker sees the one-line query and only stage 2's title_cover reads the title. Otherwise the one-line query.
    titled: override TITLED for a second binary with a different rule."""
    title, _, body = ps.partition( "\n" )
    title, body = " ".join( title.split() ), " ".join( body.split() )
    t = TITLED if titled is None else titled
    return ( title + "\n" + body if t and title and body else " ".join( ps.split() ) )[:chars]

def lang_dir( lang ):
    d = os.path.join( ROOT, lang ); os.makedirs( d, exist_ok=True ); return d

def sha_file( p ):
    with open( p, "rb" ) as fh:
        return hashlib.file_digest( fh, "sha256" ).hexdigest()

def heal_tail( p ):
    """drop an interrupted last record (no closing newline) so the next append starts on a line of its own; call before appending"""
    if not os.path.exists( p ): return
    with open( p, "rb+" ) as fh:
        size = fh.seek( 0, os.SEEK_END )
        if size == 0: return
        fh.seek( size - 1 )
        if fh.read( 1 ) == b"\n": return
        back = min( size, 1 << 20 )
        while True:                                   # find the last newline, reading backwards in growing windows
            fh.seek( size - back ); nl = fh.read( back ).rfind( b"\n" )
            if nl >= 0 or back == size: break
            back = min( size, back * 2 )
        fh.truncate( size - back + nl + 1 if nl >= 0 else 0 )

def jsonl( p ):
    if not os.path.exists( p ): return []
    out = []
    for line in open( p ):
        try:
            out.append( json.loads( line ) )
        except Exception:
            pass
    return out
