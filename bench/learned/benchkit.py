#!/usr/bin/env python3
# benchkit.py — the small pieces several bench scripts share, kept in one place so a scorer, a report and a miner cannot drift apart.
# Standard library only, no import-time work: a script run with `python3 -I` adds this directory to sys.path and imports it.
#
#   gold_lists( edit_functions )        LocAgent-exact gold of one Loc-Bench row: (files, modules, functions), first-seen order
#   cluster_boot( by_repo, fn, ... )    the repository-clustered percentile bootstrap every published interval uses (B 2000, seed 20261210)
#   diff_blocks( patch, ctx_re=None )   a unified diff's `diff --git` blocks: old/new path, added, hunk count, hunk function contexts
#
# Users: bench/learned/eval/compare.py (score, paired_ci), bench/learned/eval/report.py (boot), bench/learned/eval/harness/analyze.py
# (la_scores), bench/ltr/lbscore.py (gold_of), bench/ltr/paired.py (ci), bench/multiswe/run_multiswe.py (parse_fix_patch_blocks),
# bench/learned/multilang/mine_multiswe.py (blocks_of).
import random, re

def gold_lists( edit_functions ):
    """`path:Qual` entries (entries without a colon are not functions) -> gold files, modules (`path:Top`) and functions, each in
    first-seen order with no repeats. `C.__init__` folds into its class `C` (LocAgent-exact)."""
    gfile, gmod, gfn = [], [], []
    for e in edit_functions:
        if ":" not in e:
            continue
        f, q = e.split( ":", 1 )
        if f not in gfile: gfile.append( f )
        m = f + ":" + q.split( "." )[0]
        if m not in gmod: gmod.append( m )
        q2 = q[: -len( ".__init__" )] if q.endswith( ".__init__" ) else q
        if f + ":" + q2 not in gfn: gfn.append( f + ":" + q2 )
    return gfile, gmod, gfn

def cluster_boot( by_repo, fn, nboot=2000, seed=20261210 ):
    """95% percentile interval of fn over repository-clustered resamples. Each draw picks len(by_repo) repositories with replacement
    (sorted names, one Random(seed) stream) and passes the concatenation of their items to fn; a draw where fn returns None is dropped."""
    repos = sorted( by_repo ); rnd = random.Random( seed ); vals = []
    for _ in range( nboot ):
        pick = [ x for _ in repos for x in by_repo[repos[rnd.randrange( len( repos ) )]] ]
        v = fn( pick )
        if v is not None: vals.append( v )
    vals.sort()
    return vals[int( 0.025 * len( vals ) )], vals[int( 0.975 * len( vals ) ) - 1]

DIFF_HDR_RE = re.compile( r'^diff --git a/(.+) b/(.+)$' )

def diff_blocks( patch, ctx_re=None ):
    """one block per `diff --git` header: old and new path, added (a `new file mode` line: the file did not exist at base), hunks (its
    `@@` lines) and hunk_ctx (group 1 of every line ctx_re matches: git's own @@ ... @@ function-context strings; [] without ctx_re)"""
    blocks, cur = [], None
    for line in patch.splitlines():
        m = DIFF_HDR_RE.match( line )
        if m:
            cur = dict( old=m.group( 1 ), new=m.group( 2 ), added=False, hunks=0, hunk_ctx=[] )
            blocks.append( cur ); continue
        if cur is None: continue
        if line.startswith( "new file mode" ): cur["added"] = True
        if line.startswith( "@@" ): cur["hunks"] += 1
        m2 = ctx_re.match( line ) if ctx_re is not None else None
        if m2: cur["hunk_ctx"].append( m2.group( 1 ) )
    return blocks
