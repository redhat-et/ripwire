#!/usr/bin/env python3
# lock.py — the pooled table's data lock: the sha256 of every input pool_data.py reads for the TRAINING split (tune) and the SELECTION
# split (dev-A), per language, and of the table. Digest rule (bench/stage2/DATA_LOCK.json's): sha256 over the files in sorted name order
# of basename, a NUL byte, then the raw 32-byte sha256 of the file. The mined languages' upstream state (binaries, repos, gold) is
# bench/learned/multilang/locks/<lang>.json; this lock adds the feature files the pooled table was fit on and selected with.
#   lock.py TABLE.txt TRAIN.json OUT.json      (TRAIN.json: train_pool.py's OUT.json — the curve, the choice, the training counts)
import sys, os, json, hashlib
from pool_data import ML, PY, LANGS, WORK

def sha( fp ):
    h = hashlib.sha256()
    with open( fp, "rb" ) as f:
        for b in iter( lambda: f.read( 1 << 20 ), b"" ): h.update( b )
    return h.hexdigest()

def digest( paths ):
    h = hashlib.sha256()
    for p in sorted( paths, key=os.path.basename ):
        h.update( os.path.basename( p ).encode() + b"\0" + bytes.fromhex( sha( p ) ) )
    return { "files": len( paths ), "digest": h.hexdigest() }

def s2_file( D, d, q ):
    """the stage-2 feature file pool_data.load_lang reads for one dump (None when stage 2 did not fire)"""
    if d.get( "status" ) != "ok": return None
    run = d["runs"][q]
    if "same_as" in run: run = d["runs"][run["same_as"]]
    if not run.get( "s2_file" ): return None
    fp = os.path.join( D, "feat", "s2_" + ( q if run is d["runs"][q] else "q1200" ), run["s2_file"] )
    fp = fp if os.path.exists( fp ) else fp + ".gz"
    return fp if os.path.exists( fp ) else None

def mined( lang, q="qfull" ):
    D = os.path.join( ML, lang )
    out = { "rows": sha( os.path.join( D, f"rows_{lang}.json" ) ), "upstream_lock": f"bench/learned/multilang/locks/{lang}.json" }
    for s in ( "tune", "devA" ):
        dumps = [ os.path.join( D, "dump", l.strip() + ".json" ) for l in open( os.path.join( D, f"{s}_ids.txt" ) ) if l.strip() ]
        feats = [ f for f in ( s2_file( D, json.load( open( dp ) ), q ) for dp in dumps ) if f ]
        out[s] = { "ids": sha( os.path.join( D, f"{s}_ids.txt" ) ), "dumps": digest( dumps ), "s2_features": digest( feats ) }
    out["spans"] = sha( os.path.join( WORK, f"spans_{lang}.pkl" ) )
    return out

def python():
    t, d = PY["tune"], PY["dev"]
    feats = [ os.path.join( t["feat"], f ) for f in os.listdir( t["feat"] ) if f.endswith( ".tsv" ) ]
    ids = [ l.strip() for l in open( d["ids"]["devA"] ) if l.strip() ]
    dfeats = [ p for p in ( os.path.join( d["feat"], i.replace( "/", "__" ) + ".tsv" ) for i in ids ) if os.path.exists( p ) ]
    return { "tune": { "rows": sha( t["rows"] ), "off_ext": sha( t["off"] ), "s2_features": digest( feats ), "spans": sha( os.path.join( WORK, "spans_python_tune.pkl" ) ) },
             "devA": { "rows": sha( d["rows"] ), "off_ext": sha( d["off"] ), "ids": sha( d["ids"]["devA"] ), "s2_features": digest( dfeats ),
                       "spans": sha( os.path.join( WORK, "spans_python_dev.pkl" ) ) } }

def inputs():
    """every locked input's digest, recomputed from the files as they are now"""
    return dict( python=python(), **{ l: mined( l ) for l in LANGS } )

def flat_inputs( d, pre="" ):
    """the inputs dict as (dotted key, value) pairs, for a line-per-digest comparison"""
    out = []
    for k in sorted( d ):
        v = d[k]
        out += flat_inputs( v, f"{pre}{k}." ) if isinstance( v, dict ) else [ ( f"{pre}{k}", v ) ]
    return out

if __name__ == "__main__":
    TABLE, TRAIN, OUT = sys.argv[1:4]
    tr = json.load( open( TRAIN ) )
    lock = { "table_sha256": sha( TABLE ), "features": tr["names"], "opts": tr["opts"], "chosen_trees": tr["chosen"], "train_queries": tr["train_queries"],
             "split_counts": tr["splits"], "inputs": inputs(),
             "digest_rule": "sha256 over the files in sorted name order of: basename, a NUL byte, then the raw 32-byte sha256 of the file" }
    old = json.load( open( OUT ) ) if os.path.exists( OUT ) else {}
    for k in ( "train_cmd", "reproduced", "status", "binaries" ):   # written by hand (the run's provenance), kept across a re-lock
        if k in old: lock[k] = old[k]
    json.dump( lock, open( OUT, "w" ), indent=1, sort_keys=True ); open( OUT, "a" ).write( "\n" )
    print( f"{OUT}: table {lock['table_sha256'][:16]}, " + ", ".join( f"{l} {v['tune']['s2_features']['files']}" for l, v in lock["inputs"].items() ) )
