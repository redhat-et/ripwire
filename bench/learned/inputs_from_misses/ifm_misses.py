#!/usr/bin/env python3
# ifm_misses.py — the miss sample of the inputs-from-misses study, TUNE split only.
#   ifm_misses.py PER_LANG OUT.json SET...
# A miss = a tune instance whose final order (pooled first pass + the shipped stage-2 table, ifm_data.load) leaves a gold function at
# distinct-function place 10..199. Per instance the best-placed such gold function is the one read. Per language PER_LANG instances are
# kept: at most one per repository, repositories and instances in sha256( "ifm-miss\0" + id ) order, alternating the two place bands
# (10..49 "near", 50..199 "deep") so both are read. Nothing is chosen by looking at the code.
import sys, json, hashlib, collections
import ifm_data as D

def h( s ): return hashlib.sha256( ( "ifm-miss\0" + s ).encode() ).hexdigest()

def main():
    per, out, sets = int( sys.argv[1] ), sys.argv[2], sys.argv[3:]
    I = D.load( sets, "tune" )
    by = collections.defaultdict( list )
    for i in I:
        pl, seen = D.gold_places( i )
        miss = sorted( ( v, g ) for g, v in pl.items() if 10 <= v < 200 )
        if not miss: continue
        by[i["lang"]].append( ( i, miss[0], pl ) )
    res = []
    for lang in sorted( by ):
        cand = sorted( by[lang], key=lambda t: h( t[0]["iid"] ) )
        used, want, kept = set(), "near", []
        for _ in range( 2 ):                      # second sweep fills from either band when one runs short
            for i, ( v, g ), pl in cand:
                if len( kept ) >= per: break
                band = "near" if v < 50 else "deep"
                if i["repo"] in used or ( _ == 0 and band != want ): continue
                used.add( i["repo"] ); kept.append( ( i, v, g, pl, band ) ); want = "deep" if want == "near" else "near"
        for i, v, g, pl, band in kept:
            ext, fin = i["ext"], i["final"]
            top, seen = [], set()
            for j in fin:
                k = D.fn_key( i, ext[j] )
                if k in seen: continue
                seen.add( k ); top.append( j )
                if len( top ) >= 12: break
            gj = next( j for j in fin if D.is_gold( i, ext[j] ) and ( D.fn_key( i, ext[j] ) == g or i["gspans"].get( ( ext[j][1], ext[j][6] ), ( None, ) )[0] == g ) )
            feat = {}
            if i["key"] is not None:
                kpos = { k: n for n, k in enumerate( i["key"] ) }
                for j in top + [ gj ]:
                    n = kpos.get( ( ext[j][1], ext[j][6], ext[j][2] ) )
                    if n is not None: feat[j] = { nm: round( float( i["X"][n][c] ), 3 ) for c, nm in enumerate( i["names"] ) if nm in ( "body", "cover_rel", "name_in_task", "sizebucket", "exclusive", "revcover" ) }
            res.append( dict( iid=i["iid"], set=i["set"], lang=lang, repo=i["repo"], base_commit=i["base_commit"], band=band, gold_place=v, gold_key=g,
                              n_gold=max( len( i["gold"] ), len( i["gspans"] ) ), gold_all=i["gold"], gold_places={ k: int( x ) for k, x in pl.items() },
                              gold_row=ext[gj], gold_last=i["gspans"].get( ( ext[gj][1], ext[gj][6] ), ( None, None ) )[1],
                              top=[ ext[j] + [ D.is_gold( i, ext[j] ) ] for j in top ], feat={ str( ext[j][0] ): f for j, f in feat.items() },
                              file_rows={ p: sorted( { x[6] for x in ext if x[1] == p } ) for p in { ext[j][1] for j in top + [ gj ] } }, task=i["task"] ) )
    json.dump( res, open( out, "w" ) )
    c = collections.Counter( ( r["lang"], r["band"] ) for r in res )
    print( len( res ), dict( c ) )

if __name__ == "__main__":
    main()
