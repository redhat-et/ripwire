#!/usr/bin/env python3
# ifm_fetch.py — the source files of each instance's stage-2 block rows, read at the base commit, for the body signals (ifm_body.py).
#   ifm_fetch.py SPLIT OUTDIR [--cap=N] [--w=i/n] [--sets=a,b]
# SPLIT is tune or devA. Per set, the instances with a block, in sha256("ifm-fetch\0"+id) order, the first N (default: all); worker i
# of n takes every n-th. Mined pairs: a blobless depth-1 fetch from GitHub into IFM_WORK/co_w<i>/<repo>, deleted once the instance's
# files are read. Loc-Bench pairs (lb_*): `git show` on the frozen clone pool (IFM_LB_REPOS), read-only.
# Output: OUTDIR/<set>/<iid>.json.gz = {path: text}; a file over 400,000 characters is cut there. Resumable.
import os, sys, json, gzip, hashlib, shutil, time
import ifm_screen as SC
from ifm_digest import git, fetch_repo

def main():
    A = [ a for a in sys.argv[1:] if not a.startswith( "--" ) ]; O = dict( a[2:].split( "=", 1 ) for a in sys.argv[1:] if a.startswith( "--" ) )
    split, outdir = A[0], A[1]; cap = int( O.get( "cap", 10**9 ) ); wi, wn = map( int, O.get( "w", "0/1" ).split( "/" ) )
    work = os.path.join( os.environ["IFM_WORK"], f"w{wi}" ); local = os.environ.get( "IFM_LB_REPOS" )
    for s in O["sets"].split( "," ) if "sets" in O else ( SC.TUNE if split == "tune" else SC.DEVA ):
        I = [ i for i in SC.load( split, [ s ] ) if i["key"] is not None ]
        I.sort( key=lambda i: hashlib.sha256( ( "ifm-fetch\0" + i["iid"] ).encode() ).hexdigest() )
        os.makedirs( os.path.join( outdir, s ), exist_ok=True )
        for n, i in enumerate( I[:cap] ):
            out = os.path.join( outdir, s, i["iid"].replace( "/", "__" ) + ".json.gz" )
            if n % wn != wi or os.path.exists( out ) or os.path.exists( out + ".err" ): continue
            t0 = time.time(); lb = s.startswith( "lb_" )
            try:
                d = os.path.join( local, i["repo"].replace( "/", "__" ) ) if lb else fetch_repo( work, i["repo"], i["base_commit"] )
                texts = { p: git( d, "show", f"{i['base_commit']}:{p}" ).decode( "utf-8", "replace" )[:400000] for p in dict.fromkeys( k[0] for k in i["key"] ) }   # checked: a failed read is an .err, not an empty body
                with gzip.open( out + ".tmp", "wt" ) as fh: json.dump( texts, fh )
                os.replace( out + ".tmp", out ); print( f"{s} {n} {i['iid']} ok {len( texts )} files {time.time() - t0:.1f}s", flush=True )
            except Exception as e:
                open( out + ".err", "w" ).write( str( e ) ); print( f"{s} {n} {i['iid']} ERR {str( e )[:120]}", flush=True )
            finally:
                if not lb: shutil.rmtree( os.path.join( work, "co", i["repo"].replace( "/", "__" ) ), ignore_errors=True )

if __name__ == "__main__":
    main()
