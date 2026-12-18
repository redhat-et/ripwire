#!/usr/bin/env python3
# ml_exclude.py — the held-out repo union the multi-language miner must never train on, written once before mining, with its sha256.
#   ml_exclude.py --rows=F1,F2,...        evaluated sets' rows files (.json lists with a "repo" key): Loc-Bench, tune, dev, fresh*, fresh3 (sealed:
#                                         read for repo names only)
#                 --public=FILE           bench/learned/sets/exclude_repos_public.txt (owner/name per line)
#                 --multiswe=DIR          Multi-SWE-bench's pinned file trees (tree_<lang>.json, paths <lang>/<org>__<repo>_dataset.jsonl)
#                 --names-dir=DIR         a sealed set known by bare repo names only (one subdirectory per repo; README's 213-task set)
#                 --python-pairs=F1,...   the Python mined pairs (.jsonl): NOT excluded, listed so the overlap can be recorded
# Writes <root>/exclude/exclude_repos.txt (lower-case owner/name; "*/name" for a name-only entry), exclude_repos.sha256 (sha256 of that file),
# sources.json (per source: count and the source file's sha256; no repo names), python_pair_repos.txt. Prints counts only, never names:
# the sealed sets' names stay out of the log.
import os, sys, json, glob, hashlib
sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
import ml_common as M

def main():
    o, _ = M.C.opts( sys.argv[1:] )
    out = os.path.join( M.ROOT, "exclude" ); os.makedirs( out, exist_ok=True )
    union, src = set(), {}
    for f in [ x for x in o.get( "rows", "" ).split( "," ) if x ]:
        rs = { r["repo"].lower() for r in json.load( open( f ) ) }
        union |= rs; src[os.path.basename( f ) + "#" + M.sha_file( f )[:12]] = dict( kind="rows", repos=len( rs ), sha256=M.sha_file( f ) )
    if o.get( "public" ):
        rs = { l.strip().lower() for l in open( o["public"] ) if l.strip() }
        union |= rs; src["exclude_repos_public.txt"] = dict( kind="list", repos=len( rs ), sha256=M.sha_file( o["public"] ) )
    if o.get( "multiswe" ):
        rs = set()
        for t in sorted( glob.glob( os.path.join( o["multiswe"], "tree_*.json" ) ) ):
            for e in json.load( open( t ) ):
                b = os.path.basename( e["path"] )
                if b.endswith( "_dataset.jsonl" ):
                    org, _, name = b[: -len( "_dataset.jsonl" )].partition( "__" ); rs.add( f"{org}/{name}".lower() )
        if not rs:   # a missing or wrong directory must not write a union without Multi-SWE-bench: the previous files stay
            raise SystemExit( f"ml_exclude.py: --multiswe={o['multiswe']} yields no repositories (no tree_*.json with *_dataset.jsonl paths)" )
        union |= rs; src["multi-swe-bench"] = dict( kind="hf trees, revision 56ff018c04a38e27ada1e9d0a6d5839a51f88f0d", repos=len( rs ) )
    if o.get( "names-dir" ):
        rs = { "*/" + d.lower() for d in os.listdir( o["names-dir"] ) if os.path.isdir( os.path.join( o["names-dir"], d ) ) }
        union |= rs; src["sealed set by bare name"] = dict( kind="names", repos=len( rs ) )
    lines = sorted( union )
    p = os.path.join( out, "exclude_repos.txt" )
    open( p, "w" ).write( "".join( l + "\n" for l in lines ) )
    h = M.sha_file( p ); open( os.path.join( out, "exclude_repos.sha256" ), "w" ).write( h + "  exclude_repos.txt\n" )
    py = set()
    for f in [ x for x in o.get( "python-pairs", "" ).split( "," ) if x ]:
        for line in open( f ):
            try:
                py.add( json.loads( line )["repo"].lower() )
            except Exception:
                pass
    open( os.path.join( out, "python_pair_repos.txt" ), "w" ).write( "".join( r + "\n" for r in sorted( py ) ) )
    info = dict( entries=len( lines ), names=len( { l.split( "/", 1 )[1] for l in lines } ), sha256=h, rule=M.excluded.__doc__, sources=src,
                 python_pair_repos=len( py ) )
    json.dump( info, open( os.path.join( out, "sources.json" ), "w" ), indent=1 )
    print( json.dumps( info, indent=1 ) )

if __name__ == "__main__":
    main()
