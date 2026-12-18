import json, os, subprocess, sys, collections
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
import gold as G
rows = json.load( open( LP.LOCBENCH_ROWS ) )
REPOS = os.path.join( LP.LOCBENCH, "repos" )
def show( repo, rev, path ):
    p = subprocess.run( [ "git", "-C", f"{REPOS}/{repo.replace('/','__')}", "show", f"{rev}:{path}" ], capture_output=True )
    return p.stdout.decode( "utf-8", "replace" ) if p.returncode == 0 else None
V = { f"{how}/deco={d}/del={dl}": dict( how=how, deco=d, deleted=dl ) for how in ( "nocomment", ) for d in ( False, ) for dl in ( True, ) }
res = collections.Counter(); mism = collections.defaultdict( list )
for r in rows:
    parts = G.split_patch( r["patch"] ); olds, news = {}, {}
    for path, ( oldp, newp, hl ) in parts.items():
        if not path.endswith( ".py" ): continue
        if oldp: olds[oldp] = show( r["repo"], r["base_commit"], oldp )
        if newp: news[newp] = G.apply_hunks( olds.get( oldp, "" ) if oldp else "", hl )
    for name, o in V.items():
        ef, af, bad = G.gold_by_compare( r["patch"], olds.get, news.get, **o )
        ok = set( ef ) == set( r["edit_functions"] ); res[name] += ok
        res[name + " AF"] += set( af ) == set( r["added_functions"] )
        if not ok: mism[name].append( ( r["instance_id"], sorted( set( ef ) - set( r["edit_functions"] ) ), sorted( set( r["edit_functions"] ) - set( ef ) ) ) )
for k in sorted( res ): print( k, res[k] )
best = max( V, key=lambda k: res[k] ); print( "BEST", best )
for m in mism[best][:30]: print( " ", m )
out = sys.argv[1] if len( sys.argv ) > 1 else os.path.join( LP.ROOT, "gold_mism.json" )   # validate_gold2.py [MISMATCH_OUT.json]
os.makedirs( os.path.dirname( os.path.abspath( out ) ), exist_ok=True )
json.dump( mism, open( out, "w" ) ); print( "mismatches written to", out )
