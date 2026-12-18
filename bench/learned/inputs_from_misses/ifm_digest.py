#!/usr/bin/env python3
# ifm_digest.py — a reading digest per miss: the issue, the gold function's body, and the rows that hold the first ten places.
#   ifm_digest.py MISSES.json OUTDIR [--local=REPOS]
# Code is read at the miss's base commit. Mined pairs: a blobless depth-1 fetch from GitHub into IFM_WORK/co/<repo> (trees only; the few
# blobs read are fetched on demand), deleted after the miss's files are cached under OUTDIR/files/. Loc-Bench pairs (--local): `git show`
# on the frozen clone pool, read-only. Output: OUTDIR/<n>_<iid>.txt, and OUTDIR/files/<iid>/<path> for the files it read.
import os, sys, json, subprocess, shutil

def git( d, *a, check=True ):
    r = subprocess.run( [ "git", "-C", d, *a ], capture_output=True, timeout=600 )
    if check and r.returncode != 0: raise RuntimeError( r.stderr.decode( "utf-8", "replace" )[:300] )
    return r.stdout

def fetch_repo( work, repo, sha ):
    d = os.path.join( work, "co", repo.replace( "/", "__" ) )
    if os.path.isdir( d ): shutil.rmtree( d )
    os.makedirs( d )
    git( d, "init", "-q", "--bare" )
    git( d, "remote", "add", "origin", f"https://github.com/{repo}.git" )
    git( d, "config", "remote.origin.promisor", "true" ); git( d, "config", "remote.origin.partialclonefilter", "blob:none" )
    git( d, "fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", sha )
    return d

def body( text, l, last, cap ):
    L = text.split( "\n" ); last = min( last if last else l + cap, len( L ) )
    out = L[l - 1: min( last, l - 1 + cap )]
    return "\n".join( out ) + ( f"\n    ... ({last - l + 1 - cap} more lines)" if last - l + 1 > cap else "" )

def main():
    misses, outdir = json.load( open( sys.argv[1] ) ), sys.argv[2]
    local = next( ( a.split( "=", 1 )[1] for a in sys.argv[3:] if a.startswith( "--local=" ) ), None )
    work = os.environ["IFM_WORK"]; os.makedirs( outdir, exist_ok=True )
    for n, m in enumerate( misses ):
        out = os.path.join( outdir, f"{n:03d}_{m['iid'].replace( '/', '__' )}.txt" )
        if os.path.exists( out ): continue
        fdir = os.path.join( outdir, "files", m["iid"].replace( "/", "__" ) )
        paths = [ m["gold_row"][1] ] + [ r[1] for r in m["top"][:10] ]
        try:
            d = os.path.join( local, m["repo"].replace( "/", "__" ) ) if local else fetch_repo( work, m["repo"], m["base_commit"] )
            texts = {}
            for p in dict.fromkeys( paths ):
                t = git( d, "show", f"{m['base_commit']}:{p}" ).decode( "utf-8", "replace" )   # a failed read raises: never cached as empty source
                texts[p] = t
                fp = os.path.join( fdir, p ); os.makedirs( os.path.dirname( fp ), exist_ok=True ); open( fp, "w" ).write( t )
        except Exception as e:
            open( out + ".err", "w" ).write( str( e ) ); print( n, m["iid"], "ERR", str( e )[:100], flush=True ); continue
        finally:
            if not local: shutil.rmtree( os.path.join( work, "co", m["repo"].replace( "/", "__" ) ), ignore_errors=True )
        def nxt( p, l ):
            ls = [ x for x in m["file_rows"].get( p, [] ) if x > l ]
            return ( ls[0] - 1 ) if ls else None
        g = m["gold_row"]; S = []
        S.append( f"=== MISS {n} {m['iid']} [{m['lang']}] gold place {m['gold_place']} ({m['band']}); n_gold {m['n_gold']}; gold places {m['gold_places']}" )
        S.append( "--- ISSUE ---\n" + m["task"][:1800] + ( " …[cut]" if len( m["task"] ) > 1800 else "" ) )
        S.append( f"--- GOLD {g[4]} {g[3]}  {g[1]}:{g[6]}  feat {m['feat'].get( str( g[0] ), 'not in block' )} ---" )
        S.append( body( texts[g[1]], g[6], m["gold_last"] or nxt( g[1], g[6] ), 45 ) )
        S.append( "--- TOP 10 (final order) ---" )
        for k, r in enumerate( m["top"][:10] ):
            S.append( f"#{k + 1}{' GOLD' if r[7] else ''} {r[4]} {r[3]}  {r[1]}:{r[6]}  {m['feat'].get( str( r[0] ), '' )}" )
            if k < 4 and not r[7]: S.append( body( texts[r[1]], r[6], nxt( r[1], r[6] ), 10 ) )
        open( out, "w" ).write( "\n".join( S ) + "\n" ); print( n, m["iid"], "ok", flush=True )

if __name__ == "__main__":
    main()
