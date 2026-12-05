#!/usr/bin/env python3
# honestcut.py FILE NAME [NAME...] — the honest-cut contract of a capped --for page 1, for each NAME (int-071 round 3).
#
# Under the class budget (lookup 7,000 B, kLookupCapBytes) or the exploratory cap (10,000 B, kExploratoryCapBytes) a page 1 over its
# cap serves its bodies as pointer rows (<skip n= l= e= next=>, body_form="pointer" on the root) instead of <b> rows. A gate that pins
# what a served body looks like reads the uncapped page (RIPWIRE_CLASS_BUDGET=0 / RIPWIRE_EXPLORATORY_CAP=0) and runs this on the
# capped default beside it: each NAME's body is on page 1 as a <b n=NAME>, or it is a pointer row <skip n=NAME> whose next= serves it.
# A page that drops the body with no pointer fails. Whether the pointer's p:l-e range also rides <act read=> is REPORTED, not required:
# the pointer form (cap) grows no act range, unlike the edit form it replaces on an edit task. Comments are stripped first (legends
# spell <b>).
# Exit 0 when every NAME holds; 1 otherwise, one line per failing NAME on stdout; 2 on a usage error.
import re
import sys


def attr( tag, name ):
    m = re.search( r'\b%s="([^"]*)"' % name, tag )
    return m.group( 1 ) if m else None


def holds( page, name ):
    bodied = any( attr( r, "n" ) == name for r in re.findall( r"<b [^>]*>", page ) )
    if bodied:
        return True, "a body on page 1"
    skips = [ r for r in re.findall( r"<skip [^>]*>", page ) if attr( r, "n" ) == name ]
    act = re.search( r'<act [^>]*read="([^"]*)"', page )
    reads = act.group( 1 ).split( "," ) if act else []
    for s in skips:
        if attr( s, "next" ):
            on_act = "%s:%s-%s" % ( attr( s, "p" ), attr( s, "l" ), attr( s, "e" ) ) in reads
            return True, "a pointer row with next= (its range %s act read=)" % ( "on" if on_act else "not on" )
    return False, "neither a body on page 1 nor a pointer row with next= (skip=%r act=%r)" % (
        skips[ 0 ] if skips else None, act.group( 1 ) if act else None )


def main( argv ):
    if len( argv ) < 3:
        print( "usage: honestcut.py FILE NAME [NAME...]" )
        return 2
    with open( argv[ 1 ], encoding = "utf-8", errors = "replace" ) as fh:
        page = re.sub( r"<!--.*?-->", "", fh.read(), flags = re.S )
    bad = 0
    for name in argv[ 2: ]:
        ok, why = holds( page, name )
        print( "%s: %s" % ( name, why ) )
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit( main( sys.argv ) )
