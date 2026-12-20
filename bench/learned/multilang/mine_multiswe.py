#!/usr/bin/env python3
# mine_multiswe.py (research name nonpy/mine.py) — Task 1 (non-Python no-harm screen): mine the pinned Multi-SWE-bench release (raw/<lang>/*.jsonl, revision
# 56ff018c04a38e27ada1e9d0a6d5839a51f88f0d) into compact instances, then draw a deterministic stratified sample.
# Same eligibility rules as ripwire/bench/multiswe/run_multiswe.py classify_row (copied, not imported: the raw data is read with
# python3 -I; the diff parser is the one both share, bench/learned/benchkit.py diff_blocks, imported by path): a linked issue (resolved_issues) whose joined title+body has >= 4 words, no embedded local home path, a non-empty
# fix_patch touching >= 1 non-added file of the language family's extensions, a base sha. Query = ALL resolved issues' title+body,
# whitespace-collapsed, NOT truncated (the brief asks for the full issue text; the multiswe harness cut at 1,200 chars).
# Sample: per language a target of TARGET instances; per repo floor(min(avail, max(FLOOR, proportional share))), the rest filled in
# hash order; order key = sha256("fn073-nonpy\0" + instance_id). Writes mined_all.json (every eligible instance, no patch text) and
# sample.json (the sample, with fix_patch for gold mapping).
import hashlib, json, os, re, sys, collections
sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), ".." ) )
from benchkit import diff_blocks   # noqa: E402  (bench/learned/benchkit.py: run_multiswe.py's parse_fix_patch_blocks parser)
H = os.path.join( os.environ.get( "LEARNED_MULTISWE" ) or os.path.join( os.path.abspath( os.environ.get( "RIPWIRE_LEARNED_DATA", "learned-data" ) ), "multiswe" ), "" )   # raw/<lang>/*.jsonl in, mined_all.json + sample.json out
RAW = H + "raw/"
LOCAL_PATH_RE = re.compile( r"[/]Users[/][^/\s]+[/]|[/]home[/][^/\s]+[/]|[A-Za-z]:\\Users\\[^\\\s]+\\" )
JSX = ( "js", "jsx", "mjs", "cjs", "ts", "tsx", "mts", "cts" )
EXTS = { "c": ( "c", "h" ), "cpp": ( "cpp", "cc", "cxx", "hpp", "hh", "h", "ipp", "tpp", "mm", "c" ), "go": ( "go", ), "java": ( "java", ),
         "js": JSX, "ts": JSX, "rust": ( "rs", ) }
TARGET = int( os.environ.get( "TARGET", "50" ) ); FLOOR = 8

def issue_query( resolved ):
    parts = []
    for iss in resolved or []:
        t = ( iss.get( "title" ) or "" ).strip(); b = ( iss.get( "body" ) or "" ).strip()
        if t or b: parts.append( ( t + "\n" + b ).strip() )
    return " ".join( "\n\n".join( parts ).split() )

def classify( row, lang ):
    resolved = row.get( "resolved_issues" ) or []
    if not resolved: return None, "no_resolved_issue"
    q = issue_query( resolved )
    if len( q.split() ) < 4: return None, "issue_too_short"
    if LOCAL_PATH_RE.search( q ): return None, "embedded_local_path"
    fp = row.get( "fix_patch" ) or ""
    if not fp.strip(): return None, "empty_fix_patch"
    bl = diff_blocks( fp ); ex = EXTS[lang]
    keep = lambda p: "." in p and p.rsplit( ".", 1 )[-1].lower() in ex
    gf = sorted( { b["old"] for b in bl if not b["added"] and keep( b["old"] ) } )
    if not gf: return None, "no_gold_of_language"
    sha = ( row.get( "base" ) or {} ).get( "sha" )
    if not sha: return None, "no_base_sha"
    hunks = sum( b["hunks"] for b in bl if not b["added"] and keep( b["old"] ) )
    iid = row.get( "instance_id" ) or f"{row['org']}__{row['repo']}-{row['number']}"
    return dict( instance_id=iid, lang=lang, org=row["org"], repo=row["repo"], number=row.get( "number" ), base_sha=sha, query=q,
                 qlen=len( q ), gold_files=gf, hunks=hunks, fix_patch=fp ), "kept"

def okey( iid ): return hashlib.sha256( ( "fn073-nonpy\0" + iid ).encode() ).hexdigest()

def main():
    allm, stats, sample = {}, {}, {}
    for lang in sorted( os.listdir( RAW ) ):
        st = collections.Counter(); insts = []
        for fn in sorted( os.listdir( RAW + lang ) ):
            if not fn.endswith( ".jsonl" ): continue
            with open( RAW + lang + "/" + fn, encoding="utf-8" ) as fh:
                for line in fh:
                    if not line.strip(): continue
                    row = json.loads( line ); st["scanned"] += 1
                    inst, why = classify( row, lang ); st[why] += 1
                    if inst: insts.append( inst )
                    del row
        insts.sort( key=lambda i: i["instance_id"] ); stats[lang] = dict( st )
        allm[lang] = insts
        by = collections.defaultdict( list )
        for i in insts: by[f"{i['org']}/{i['repo']}"].append( i )
        for r in by: by[r].sort( key=lambda i: okey( i["instance_id"] ) )
        n = len( insts ); want = min( TARGET, n ); take = {}
        for r, l in by.items(): take[r] = min( len( l ), max( FLOOR, int( want * len( l ) / n ) ) )
        while sum( take.values() ) > want:                      # trim the largest allocation first (deterministic)
            r = max( take, key=lambda x: ( take[x], x ) ); take[r] -= 1
        pool = sorted( ( i for r, l in by.items() for i in l[take[r]:] ), key=lambda i: okey( i["instance_id"] ) )
        extra = want - sum( take.values() )
        chosen = [ i for r, l in by.items() for i in l[:take[r]] ] + pool[:extra]
        sample[lang] = sorted( chosen, key=lambda i: okey( i["instance_id"] ) )
        print( f"{lang}: eligible {n} in {len( by )} repos {dict( ( r, len( l ) ) for r, l in sorted( by.items() ) )}; stats {dict( st )}", file=sys.stderr )
        print( f"   sample {len( sample[lang] )}: " + str( dict( collections.Counter( f"{i['org']}/{i['repo']}" for i in sample[lang] ) ) ), file=sys.stderr )
    slim = { l: [ { k: v for k, v in i.items() if k != "fix_patch" and k != "query" } for i in v ] for l, v in allm.items() }
    json.dump( dict( revision="56ff018c04a38e27ada1e9d0a6d5839a51f88f0d", stats=stats, instances=slim ), open( H + "mined_all.json", "w" ) )
    json.dump( dict( revision="56ff018c04a38e27ada1e9d0a6d5839a51f88f0d", target=TARGET, floor=FLOOR, sample=sample ), open( H + "sample.json", "w" ) )

if __name__ == "__main__":
    main()
