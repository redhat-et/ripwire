# entities.py — LocAgent's (gersteinlab/LocAgent dependency_graph/build_graph.py) code-entity set for one commit, read
# straight from git objects (no checkout):
#   * every *.py file, skipping symlinks and any directory whose relative path contains ".git" (their SKIP_DIRS substring
#     test), and skipping files that fail to decode or parse (their `except (UnicodeDecodeError, SyntaxError): continue`)
#   * entities = their CodeAnalyzer: every ClassDef and (Async)FunctionDef, nested ones included as "outer.inner";
#     a class's sync `__init__` is skipped together with everything nested in it; code = ast.get_source_segment
#   * test entities dropped with their is_test_file (any of path.lower().split(' ','_','/') startswith 'test')
import ast, os, re, subprocess, warnings
warnings.filterwarnings( "ignore", category=SyntaxWarning )

def is_test_file( path ):
    return any( w.startswith( "test" ) for w in re.split( r" |_|\/", path.lower() ) )

def skip_dir( path ):
    d = os.path.dirname( path )
    return ".git" in d

class _Analyzer( ast.NodeVisitor ):
    def __init__( self, src ):
        self.src, self.nodes, self.names, self.types = src, [], [], []
    def visit_ClassDef( self, node ):
        self.nodes.append( ( ".".join( self.names + [ node.name ] ), "class", node ) )
        self.names.append( node.name ); self.types.append( "class" )
        self.generic_visit( node )
        self.names.pop(); self.types.pop()
    def visit_FunctionDef( self, node ):
        if self.types and self.types[-1] == "class" and node.name == "__init__": return
        self._func( node )
    def visit_AsyncFunctionDef( self, node ):
        self._func( node )
    def _func( self, node ):
        self.nodes.append( ( ".".join( self.names + [ node.name ] ), "function", node ) )
        self.names.append( node.name ); self.types.append( "function" )
        self.generic_visit( node )
        self.names.pop(); self.types.pop()

def analyze( src ):
    # -> [(qualname, kind, code)] or None when the file does not parse
    try: tree = ast.parse( src )
    except ( SyntaxError, ValueError, MemoryError ): return None
    a = _Analyzer( src )
    try: a.visit( tree )
    except RecursionError: pass
    out = []
    for name, kind, node in a.nodes:
        code = ast.get_source_segment( src, node )
        if code is not None: out.append( ( name, kind, code ) )
    return out

class GitReader:
    # one long-lived `git cat-file --batch` per repo
    def __init__( self, repo_dir ):
        self.repo = repo_dir
        self.p = subprocess.Popen( [ "git", "-C", repo_dir, "cat-file", "--batch" ], stdin=subprocess.PIPE, stdout=subprocess.PIPE )
    def blob( self, sha ):
        self.p.stdin.write( ( sha + "\n" ).encode() ); self.p.stdin.flush()
        hdr = self.p.stdout.readline().decode().split()
        if len( hdr ) < 3 or hdr[1] == "missing": return None
        data = self.p.stdout.read( int( hdr[2] ) ); self.p.stdout.read( 1 )
        return data
    def close( self ):
        self.p.stdin.close(); self.p.wait()

def py_files( repo_dir, commit ):
    # [(path, blob_sha)] for regular *.py files at commit (symlinks = mode 120000 are excluded)
    p = subprocess.run( [ "git", "-C", repo_dir, "ls-tree", "-r", "-z", commit ], capture_output=True, check=True )
    out = []
    for ent in p.stdout.split( b"\0" ):
        if not ent: continue
        meta, path = ent.split( b"\t", 1 )
        mode, typ, sha = meta.split()
        path = path.decode( "utf-8", "surrogateescape" )
        if typ != b"blob" or mode == b"120000" or not path.endswith( ".py" ) or skip_dir( path ): continue
        out.append( ( path, sha.decode() ) )
    return out

_blob_memo = {}
def commit_entities( reader, repo_dir, commit, drop_tests=True ):
    # -> list of (path, qualname, kind, code) and stats
    ents, nfiles, nbad = [], 0, 0
    for path, sha in py_files( repo_dir, commit ):
        if drop_tests and is_test_file( path ): continue
        if sha not in _blob_memo:
            raw = reader.blob( sha )
            try: src = raw.decode( "utf-8" ) if raw is not None else None
            except UnicodeDecodeError: src = None
            _blob_memo[sha] = analyze( src ) if src is not None else None
        res = _blob_memo[sha]
        nfiles += 1
        if res is None: nbad += 1; continue
        ents += [ ( path, n, k, c ) for n, k, c in res ]
    return ents, dict( files=nfiles, unparsable=nbad )
