#!/usr/bin/env python3
# Fetch the dev rows' missing base commits into the existing clones (LEARNED_REPOS), one `git fetch --depth=1 origin <sha>` each — the
# same shallow shape the clones already have. Stops when free disk drops under 10 GiB. Usage: fetch_bases.py [LIMIT]
import json, os, shutil, subprocess, sys, time
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )   # bench/learned: learned_paths
import learned_paths as LP
REPOS = LP.REPOS
rows = json.load( open( os.path.join( LP.DEV, "frozen", "ds", "rows_dev_mined.json" ) ) )
LIMIT = int( sys.argv[1] ) if len( sys.argv ) > 1 else None
def free(): return LP.free_bytes( REPOS ) / 2**30
todo = []
for r in rows:
    d = os.path.join( REPOS, r["repo"].replace( "/", "__" ) )
    if not os.path.isdir( d ): continue
    if subprocess.run( [ "git", "-C", d, "cat-file", "-e", r["base_commit"] + "^{commit}" ], capture_output=True ).returncode != 0:
        todo.append( ( d, r["base_commit"] ) )
todo = sorted( set( todo ) )
print( f"# missing {len( todo )} commits; free {free():.1f} GiB", flush=True )
ok = bad = 0; t0 = time.time(); f0 = free()
for n, ( d, sha ) in enumerate( todo[:LIMIT] ):
    if free() < 10: print( f"# STOP: free disk {free():.1f} GiB < 10", flush=True ); break
    for attempt in range( 3 ):   # a 'shallow file has changed' race clears on retry
        p = subprocess.run( [ "git", "-C", d, "fetch", "--quiet", "--no-tags", "--depth=1", "origin", sha ], capture_output=True, text=True, timeout=900 )
        if p.returncode == 0: break
        time.sleep( 2 )
    if p.returncode == 0: ok += 1
    else: bad += 1; print( f"# fail {os.path.basename( d )} {sha[:10]}: {p.stderr.strip()[-200:]}", flush=True )
    if ( n + 1 ) % 50 == 0: print( f"# {n+1}/{len( todo )} ok={ok} fail={bad} {time.time()-t0:.0f}s free {free():.1f} GiB", flush=True )
print( f"# done ok={ok} fail={bad} in {time.time()-t0:.0f}s; free {f0:.1f} -> {free():.1f} GiB", flush=True )
