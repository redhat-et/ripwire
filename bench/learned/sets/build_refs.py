#!/usr/bin/env python3
# build_refs.py — write the question-set REFERENCES committed in bench/learned/sets/ from the (uncommitted) rows files. References, not
# text: per row only (instance id, repo, PR, issue number, base commit) and a 16-hex digest of the whole source row, so a re-mine can be
# checked row by row (pipeline.py mine --verify) without this repository redistributing any issue text or patch.
#   build_refs.py --tune ROWS --dev ROWS --dev-eval IDS --fresh ROWS --fresh2 ROWS --fresh3 ROWS --pairs JSONL --pairs-ext JSONL
#                 --pairs-filtered JSONL --locbench ROWS [--out DIR]
# fresh3 is SEALED (reserved for one final claim): its ids and repos are never written; only sha256 commitments of the sorted id list and
# of the sorted lower-case repo list go into SETS.json, and every mined pair from one of its repos (exact name, or the same repo name
# under another owner, f1_filter.py's rule) is left out of the pair lists and counted.
import argparse, gzip, hashlib, json, os, sys

HERE = os.path.dirname( os.path.abspath( __file__ ) )
# Held-out sets' reference files (fresh253, fresh2) are never written into the repo: no held-out ids are committed. SETS.json still pins
# their sha256. pipeline.py reads them from the same place.
HELDOUT_OUT = os.environ.get( "RIPWIRE_SETS_DIR" ) or os.path.join( os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) ), "sets" )


def sha_file( p ): return hashlib.sha256( open( p, "rb" ).read() ).hexdigest()


def sha_text( t ): return hashlib.sha256( t.encode() ).hexdigest()


def row_digest( r ):
    """16 hex of sha256 over the row as canonical JSON (sorted keys, no spaces, UTF-8): any change to any field changes it"""
    return hashlib.sha256( json.dumps( r, sort_keys=True, ensure_ascii=False, separators=( ",", ":" ) ).encode() ).hexdigest()[:16]


def commitment( items ):
    """sha256 of the sorted items, one per line, each line ending in a newline"""
    return sha_text( "".join( f"{x}\n" for x in sorted( items ) ) )


def load_rows( p ): return json.load( open( p ) )


def load_jsonl( p ):
    out = []
    for line in open( p ):
        try:
            out.append( json.loads( line ) )
        except ValueError:
            pass
    return out


def write_tsv( path, header, rows ):
    """header + rows, tab-separated, '\\n' line ends; .gz paths are gzipped with mtime 0 (deterministic bytes)"""
    text = "\t".join( header ) + "\n" + "".join( "\t".join( str( v ) for v in r ) + "\n" for r in rows )
    os.makedirs( os.path.dirname( os.path.abspath( path ) ), exist_ok=True )
    if path.endswith( ".gz" ):
        with open( path, "wb" ) as fh, gzip.GzipFile( fileobj=fh, mode="wb", mtime=0, filename="" ) as gz:
            gz.write( text.encode() )
    else:
        open( path, "w" ).write( text )
    return sha_file( path )


ROW_HDR = [ "instance_id", "repo", "pr", "issue", "base_commit", "row16" ]


def row_refs( rows ):
    return [ ( r["instance_id"], r["repo"], r.get( "pr_number", "" ), r.get( "issue_number", "" ), r["base_commit"], row_digest( r ) ) for r in rows ]


def main():
    ap = argparse.ArgumentParser()
    for k in ( "tune", "dev", "dev-eval", "fresh", "fresh2", "fresh3", "pairs", "pairs-ext", "pairs-filtered", "locbench" ):
        ap.add_argument( "--" + k, required=True )
    ap.add_argument( "--out", default=HERE )
    ap.add_argument( "--heldout-out", default=HELDOUT_OUT )
    a = ap.parse_args()
    out = {}
    # ── evaluated sets ──
    tune = load_rows( a.tune )
    out["tune"] = dict( file="tune.tsv", rows_sha256=sha_file( a.tune ), n=len( tune ), repos=len( { r["repo"] for r in tune } ),
                        tsv_sha256=write_tsv( os.path.join( a.out, "tune.tsv" ), ROW_HDR, row_refs( tune ) ) )
    dev = load_rows( a.dev )
    ev = { l.strip() for l in open( a.dev_eval ) if l.strip() }
    half = lambda iid: "A" if int( hashlib.sha256( ( "fn074-dev\0" + iid ).encode() ).hexdigest(), 16 ) % 2 == 0 else "B"
    dref = [ ref + ( half( r["instance_id"] ), int( r["instance_id"] in ev ) ) for r, ref in zip( dev, row_refs( dev ) ) ]
    out["dev"] = dict( file="dev.tsv", rows_sha256=sha_file( a.dev ), n=len( dev ), repos=len( { r["repo"] for r in dev } ),
                       devA=sum( 1 for d in dref if d[6] == "A" ), devB=sum( 1 for d in dref if d[6] == "B" ),
                       devA_eval=sum( 1 for d in dref if d[6] == "A" and d[7] ), devB_eval=sum( 1 for d in dref if d[6] == "B" and d[7] ),
                       eval_ids_sha256=sha_file( a.dev_eval ),
                       tsv_sha256=write_tsv( os.path.join( a.out, "dev.tsv" ), ROW_HDR + [ "half", "evaluable" ], dref ) )
    for name, p in ( ( "fresh253", a.fresh ), ( "fresh2", a.fresh2 ) ):
        rs = load_rows( p )
        out[name] = dict( file=f"{name}.tsv", rows_sha256=sha_file( p ), n=len( rs ), repos=len( { r["repo"] for r in rs } ), status="spent",
                          tsv_sha256=write_tsv( os.path.join( a.heldout_out, f"{name}.tsv" ), ROW_HDR, row_refs( rs ) ) )
    f3 = load_rows( a.fresh3 )
    f3repos = { r["repo"].lower() for r in f3 }
    out["fresh3"] = dict( status="SEALED: reserved for one final claim; ids and repos are not committed", rows_sha256=sha_file( a.fresh3 ),
                          n=len( f3 ), repos=len( f3repos ), ids_sorted_sha256=commitment( r["instance_id"] for r in f3 ),
                          repos_sorted_lower_sha256=commitment( f3repos ),
                          commitment_rule="sha256 of the sorted items joined as '<item>\\n' each (ids as written; repos lower-cased)" )
    lb = load_rows( a.locbench )
    out["locbench560"] = dict( dataset="czlll/Loc-Bench_V1", config="default", split="test", revision="c44cf3b74e07ca642cec841b471a9939907c12a7",
                               rows_sha256=sha_file( a.locbench ), n=len( lb ), repos=len( { r["repo"] for r in lb } ),
                               note="public; fetched 2026-12-10 through the datasets-server rows API (bench/locbench/run_locbench.py fetch_rows); the "
                                    "dataset's last commit (2025-04-27) predates the fetch, so that revision is the one the rows came from" )
    # ── the exclusion list: every repo of every evaluated set; fresh3's repos only as a commitment ──
    public = set()
    for rs in ( tune, dev, lb, load_rows( a.fresh ), load_rows( a.fresh2 ) ):
        public |= { r["repo"].lower() for r in rs }
    f3_only = f3repos - public
    open( os.path.join( a.out, "exclude_repos_public.txt" ), "w" ).write( "".join( f"{r}\n" for r in sorted( public ) ) )
    out["exclude_repos"] = dict( file="exclude_repos_public.txt", public=len( public ), fresh3_only=len( f3_only ), union=len( public | f3repos ),
                                 union_sorted_sha256=commitment( public | f3repos ), public_sha256=sha_file( os.path.join( a.out, "exclude_repos_public.txt" ) ),
                                 rule="f1_filter.py: a mined pair is excluded when its repo (lower-case) is in the union, or its repo NAME (after the "
                                      "owner) is the name of a repo in the union (forks and renames)" )
    f3names = { r.split( "/", 1 )[1] for r in f3repos }

    def sealed( repo ):
        return repo.lower() in f3repos or repo.lower().split( "/", 1 )[1] in f3names

    # ── mined pairs: status-ok records of the first fetch and of the ext miner; `ft` marks the 35,420 f1_filter.py kept ──
    kept = { ( r["repo"].lower(), str( r["pr"] ) ) for r in load_jsonl( a.pairs_filtered ) }
    PHDR = [ "repo", "pr", "issue", "base_commit", "row16", "ft" ]
    for name, p, fn in ( ( "pairs_first", a.pairs, "pairs_first.tsv" ), ( "pairs_ext", a.pairs_ext, "pairs_ext.tsv" ) ):
        recs = [ r for r in load_jsonl( p ) if r.get( "status" ) == "ok" ]
        drop = [ r for r in recs if sealed( r["repo"] ) ]
        keep = sorted( ( r for r in recs if not sealed( r["repo"] ) ), key=lambda r: ( r["repo"].lower(), int( r["pr"] ) ) )
        refs = [ ( r["repo"], r["pr"], r.get( "issue_number", "" ), r["base"], row_digest( r ), int( ( r["repo"].lower(), str( r["pr"] ) ) in kept ) ) for r in keep ]
        out[name] = dict( file=fn, source_sha256=sha_file( p ), ok=len( recs ), listed=len( keep ), withheld_fresh3_repo=len( drop ),
                          ft_kept=sum( x[5] for x in refs ), tsv_sha256=write_tsv( os.path.join( a.out, fn ), PHDR, refs ) )
    out["pairs_filtered"] = dict( source_sha256=sha_file( a.pairs_filtered ), n=len( kept ) )
    json.dump( out, open( os.path.join( a.out, "SETS.json" ), "w" ), indent=1, sort_keys=True )
    print( json.dumps( { k: { kk: v[kk] for kk in v if kk in ( "n", "listed", "withheld_fresh3_repo", "tsv_sha256" ) } for k, v in out.items() }, indent=1 ) )


if __name__ == "__main__":
    main()
