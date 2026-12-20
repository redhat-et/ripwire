#!/usr/bin/env python3
# ifm_clusters.py — the miss-reason table of bench/learned/INPUTS_FROM_MISSES.md from reasons.tsv (one line per miss that was read).
#   ifm_clusters.py [reasons.tsv]
# A miss carries one or more tags; its FIRST tag decides its cluster ("primary"), and "any" counts every cluster a miss touches.
import os, sys, collections

CLUSTERS = (
    ( "A", "no observable property: undetermined, collateral edit, or more gold than the window holds", "UNDETERMINED COLLATERAL SATURATION GRANULARITY ARTIFACT" ),
    ( "B", "the row's qualifier (class, file stem, directory) is spelled in the issue, as words or as a phrase", "QUALIFIER SEQMATCH NAMEPHRASE SCOPEPHRASE SIGTYPE COMPONENT NAMEDFILE" ),
    ( "C", "loose word match: inflection, prefix, joined or split words", "LOOSENAME MORPH LOOSEBODY VOCAB SYNTAXWORD" ),
    ( "D", "twin or sibling of a gold that is placed (stage 2 has the columns: family, twin_*)", "LIFECYCLE MINPAIR TWINSET DECLDUP OVERRIDETWIN DECLTWIN TWINCOPY" ),
    ( "E", "graph partner or quoted identifier (tried: call hops, shared fields, d_ident, k_exact)", "CALLSITES FIELDUSERS ENUMSPREAD FEATURESPREAD DISPATCHTABLE APIUSE CODEQUOTE IDENT IDENTWRITER FLAGDEF CONFIGKEY ROLE ERRLOG" ),
    ( "F", "query noise: template comments, pasted logs and configuration", "LOGNOISE TEMPLATENOISE" ),
    ( "G", "the issue is not in English", "NONENGLISH" ),
    ( "H", "platform or build guard", "PLATFORM GUARD" ),
    ( "I", "non-core winners: vendored code, samples, bundles (the first pass has is_vendored_path)", "NONCORE VENDORED" ),
    ( "J", "option wiring or entry point", "OPTIONWIRING ENTRYPOINT" ),
    ( "K", "rows that are not functions hold the head", "KINDFLOOD" ),
    ( "L", "stage-2 body score 0 on a real body", "BODYBUG" ) )
OF = { t: c for c, _, ts in CLUSTERS for t in ts.split() }

def main():
    f = sys.argv[1] if len( sys.argv ) > 1 else os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "reasons.tsv" )
    rows = [ l.rstrip( "\n" ).split( "\t" ) for l in open( f ) ][1:]
    first, anyc, band, langs = collections.Counter(), collections.Counter(), collections.defaultdict( collections.Counter ), collections.defaultdict( set )
    for r in rows:
        cs = [ OF[t] for t in r[7].replace( "(", "+" ).replace( ")", "" ).split( "+" ) if t.strip() ]
        first[cs[0]] += 1; band[cs[0]][r[4]] += 1
        for c in set( cs ): anyc[c] += 1; langs[c].add( r[3] )
    print( f"{len( rows )} misses: " + ", ".join( f"{k} {v}" for k, v in sorted( collections.Counter( r[3] for r in rows ).items() ) )
           + "; " + ", ".join( f"{k} {v}" for k, v in sorted( collections.Counter( r[4] for r in rows ).items() ) ) )
    print( "\n| | cluster | primary | near / deep | any tag | languages |\n|---|---|---|---|---|---|" )
    for c, d, _ in CLUSTERS:
        print( f"| {c} | {d} | {first[c]} | {band[c]['near']} / {band[c]['deep']} | {anyc[c]} | {len( langs[c] )} |" )

if __name__ == "__main__":
    main()
