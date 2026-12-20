#!/usr/bin/env python3
# redump_data.py — redump.py's output as pool_data instances, so train_pool.py and screen.py read it unchanged (their --redump=OUT:CFG).
#   load( lang, cfg, out ) -> dict( names, inst, miss ), one language over every set redump.py wrote for it:
#     a mined language   <lang> (tune + devA) and its round 2 (<lang>_r2_tune, <lang>_r2_devA) where present
#     python             Loc-Bench (lb_tune, lb_devA) and round 2 (py2_tune, py2_devA)
# Each instance mirrors pool_data's own loaders for its source, so labels and metrics mean what they meant before:
#   base   mined: the config's first 200 rows as (path, id, id, line) (load_lang's run-B rows); Loc-Bench: every ext row as
#          (path, name, canon, line) (load_py's)
#   X, key, kind, y   the config's block feature dump; y = gold by qualified name or by the source's gold span (mined)
#   gfn, gfile        pool_data.gold_of over the source rows' edit_functions; split from the set; head = the block's headRows
#   base_names        each base row's name, so pool_eval.place matches block rows by (path, line, name) as the binary does
#   trim_base         base and base_names cut to the rows a score can reach (the first 300, and every row a block row matches)
#   spans  (path, line) -> last line for pool_feats' nested / n_inner. mined and round 2: the source pair's own LTR dump (pool_spans.py's
#          rule; the LTR candidate pool is the same rows under any first-pass table); Loc-Bench: Python's ast at the base commit over the
#          block's .py files (read-only `git cat-file` on the frozen clone pool), recomputed because a new order brings new files
# Cached per (out, cfg, lang) in POOL_WORK/redump/, keyed by the full output path and a fingerprint of its record files (name, size).
import os, sys, json, gzip, glob, pickle, hashlib, collections
HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path.insert( 0, os.path.join( HERE, "..", "..", "stage2", "pooled" ) )
import pool_data as PD
import pool_spans as PS
import redump as RD

LANG_SETS = { **{ l: ( l, f"{l}_r2_tune", f"{l}_r2_devA" ) for l in PD.LANGS }, "python": ( "lb_tune", "lb_devA", "py2_tune", "py2_devA" ) }
HEAD_OF = { "r50h20": 20, "r50h50": 50, "r100h50": 50 }

def source_dir( s ):
    return None if s.startswith( "lb_" ) else RD.mined_dir( s )[0]

def rows_path( s ):
    """the source rows file a set's gold and issue text come from"""
    if s.startswith( "lb_" ): return PD.PY["tune" if s == "lb_tune" else "dev"]["rows"]
    return os.path.join( source_dir( s ), "rows_python_" + s[4:] + ".json" if s.startswith( "py2_" ) else f"rows_{s}.json" )

def source_rows( s ):
    return { r["instance_id"]: r for r in json.load( open( rows_path( s ) ) ) }

def split_of( s ):
    """-> {iid: split} for a mined language (its id files), else the one split the set is"""
    if s == "lb_tune": return collections.defaultdict( lambda: "tune" )
    if s.startswith( "lb_" ) or s.startswith( "py2_" ) or "_r2_" in s: return collections.defaultdict( lambda: s.rsplit( "_", 1 )[1] )
    out = {}
    for sp in ( "tune", "devA" ):
        for l in open( os.path.join( source_dir( s ), f"{sp}_ids.txt" ) ):
            if l.strip(): out[l.strip()] = sp
    return out

BASE_TOP = 300   # trim_base keeps this many leading rows: above the 200 that pool_eval's metrics read, by more than a block's lead

def trim_base( inst ):
    """keep the base rows the scores can reach: the first BASE_TOP, and every row a block row matches by (path, line, name). place's
    answer is the lead (block rows) then the unused base rows in order, and metrics read its first 200 rows, so they are the same rows
    either way. Loc-Bench keeps every ext row as base (850 an instance), which made the Python cache 3.1 GB loaded."""
    keys = { ( p, l, n ) for p, l, n in inst["key"] } if inst["key"] is not None else set()
    keep = [ n for n, b in enumerate( inst["base"] ) if n < BASE_TOP or ( b[0], b[3], inst["base_names"][n] ) in keys ]
    if len( keep ) < len( inst["base"] ):
        inst["base"] = [ inst["base"][n] for n in keep ]; inst["base_names"] = [ inst["base_names"][n] for n in keep ]
    return inst

def fingerprint( lang, cfg, out ):
    """the cache identity: the full output path and every record and feature file this load reads (name, size)"""
    h = hashlib.sha256( f"{os.path.abspath( os.path.normpath( out ) )}\0{cfg}\0{lang}".encode() )
    for s in LANG_SETS[lang]:
        for f in sorted( glob.glob( os.path.join( out, s, "*.json.gz" ) ) + glob.glob( os.path.join( out, s, "feat", cfg, "*.tsv.gz" ) ) ):
            h.update( f"\0{os.path.relpath( f, out )}\0{os.path.getsize( f )}".encode() )
    return h.hexdigest()[:16]

def load( lang, cfg, out ):
    cache = os.path.join( PD.WORK, "redump", f"{os.path.basename( os.path.normpath( out ) )}_{cfg}_{lang}_{fingerprint( lang, cfg, out )}.pkl" )
    if os.path.exists( cache ): return pickle.load( open( cache, "rb" ) )
    inst, names, miss = [], None, collections.Counter()
    for s in LANG_SETS[lang]:
        files = sorted( glob.glob( os.path.join( out, s, "*.json.gz" ) ) )
        if not files: continue
        rows, split, d = source_rows( s ), split_of( s ), source_dir( s )
        git = {}
        for f in files:
            e = json.load( gzip.open( f ) )
            if e.get( "status" ) != "ok": miss[f"{s}:{e.get( 'status', '?' )[:30]}"] += 1; continue
            iid = e["iid"]; ext = e["configs"][cfg]["ext"]; row = rows[iid]
            canon_of = { ( x[1], x[6] ): x[3] for x in ext }
            base = [ ( x[1], x[2], x[3], x[6] ) for x in ext ] if s.startswith( "lb_" ) else [ ( x[1], x[3], x[3], x[6] ) for x in ext[:200] ]
            gfn, gfile = PD.gold_of( row["edit_functions"] )
            gspans = { ( g[0], g[2] ) for g in row.get( "gold_spans", [] ) }
            X = key = y = kind = None; sp = {}
            fp = os.path.join( out, s, "feat", cfg, iid.replace( "/", "__" ) + ".tsv.gz" )
            if os.path.exists( fp ):
                nm, X, key, kind = PD.read_feat( fp )
                if names is None: names = nm
                assert nm == names, fp
                y = PD.label( key, canon_of, gfn, gspans )
                if s.startswith( "lb_" ):
                    if e["repo"] not in git: git[e["repo"]] = PS.GitReader( os.path.join( PS.REPOS, e["repo"].replace( "/", "__" ) ) )
                    sp = PS.blob_spans( git[e["repo"]], e["base_commit"], { k[0] for k in key }, miss )
                else:
                    sp = PS.pair_ltr_spans( d, iid )
            else: miss[f"{s}:no-s2-dump"] += 1
            inst.append( dict( iid=iid, lang=lang, repo=e["repo"], split=split[iid], base=base, C=None, gfn=gfn, gfile=gfile, X=X, key=key, y=y,
                               kind=kind, task=row.get( "problem_statement", "" ), head=HEAD_OF[cfg], spans=sp, set=s, names=nm if X is not None else None,
                               base_names=[ x[2] for x in ( ext if s.startswith( "lb_" ) else ext[:200] ) ] ) )
            trim_base( inst[-1] )
        for g in git.values(): g.close()
    res = dict( names=names, inst=inst, miss=dict( miss ) )
    PD.publish( res, cache )   # a temp file unique to this writer: two fits can load the same set at once
    return res

if __name__ == "__main__":
    out, cfg = sys.argv[1], sys.argv[2]
    for lang in sys.argv[3:]:
        R = load( lang, cfg, out ); I = R["inst"]
        sp = collections.Counter( ( i["set"], i["split"] ) for i in I )
        nd = [ i for i in I if i["X"] is not None ]
        known = sum( ( p, l ) in i["spans"] for i in nd for p, l, _ in i["key"] ); rows = sum( len( i["key"] ) for i in nd )
        print( f"{lang} {cfg}: {len( I )} instances {dict( sp )}; {len( nd )} with a block dump, {sum( 1 for i in nd if i['y'].sum() > 0 )} with gold "
               f"in it; span known for {100.0 * known / max( rows, 1 ):.1f}% of block rows; miss {R['miss']}", flush=True )
