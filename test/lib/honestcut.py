#!/usr/bin/env python3
# honestcut.py FILE NAME [NAME...] — the honest-cut contract of a capped --for page 1, for each NAME (int-071 round 3).
# honestcut.py FILE --from REF       — the same for every body REF (the uncapped twin) serves or points at (<b>/<skip> n=); a REF
#                                      naming none fails (a vacuous arm is not a pass).
#
# Under the class budget (lookup 7,000 B, kLookupCapBytes) or the exploratory cap (10,000 B, kExploratoryCapBytes) a page 1 over its
# cap serves its bodies as pointer rows (<skip n= l= e= next=>, body_form="pointer" on the root) instead of <b> rows. A gate that pins
# what a served body looks like reads the uncapped page (RIPWIRE_CLASS_BUDGET=0 / RIPWIRE_EXPLORATORY_CAP=0) and runs this on the
# capped default beside it: each NAME's body is on page 1 as a <b n=NAME>, or it is a pointer row <skip n=NAME> whose next= serves it
# (an --expand selector naming that row's file, line and name: serves() below).
# A page that drops the body with no pointer fails. Whether the pointer's p:l-e range also rides <act read=> is REPORTED, not required:
# the pointer form (cap) grows no act range, unlike the edit form it replaces on an edit task. Comments are stripped first (legends
# spell <b>).
# Exit 0 when every NAME holds; 1 otherwise, one line per failing NAME on stdout; 2 on a usage error.
import re
import sys


def attr( tag, name ):
    m = re.search( r'\b%s="([^"]*)"' % name, tag )
    return m.group( 1 ) if m else None


# CodeRabbit #1009 #11: any non-empty next= used to pass. A pointer row's next= must serve THAT body: an --expand selector naming
# the row's own definition — `P:L:NAME` (the row's p= and a line L inside its served range l=..e=), `P:NAME` or the bare NAME
# (shell-quoted or not). CodeRabbit #1030: a wrapped definition (`template<…>`, `export`, a decorator) is served from its wrapper,
# so l= precedes the definition line the selector names; any line outside l=..e= still fails.
def in_range( line, skip ):
    lo, hi = attr( skip, "l" ), attr( skip, "e" ) or attr( skip, "l" )
    try:
        return int( lo ) <= int( line ) <= int( hi )
    except ( TypeError, ValueError ):
        return False


def serves( skip, name ):
    m = re.match( r"--expand=(?:'([^']*)'|(\S+))(?:\s|$)", attr( skip, "next" ) or "" )
    if not m:
        return False
    parts = ( m.group( 1 ) if m.group( 1 ) is not None else m.group( 2 ) ).split( ":" )
    if parts[ -1 ] != name:
        return False
    if len( parts ) >= 2 and parts[ 0 ] != attr( skip, "p" ):
        return False
    return len( parts ) < 3 or in_range( parts[ 1 ], skip )


def holds( page, name ):
    bodied = any( attr( r, "n" ) == name for r in re.findall( r"<b [^>]*>", page ) )
    if bodied:
        return True, "a body on page 1"
    skips = [ r for r in re.findall( r"<skip [^>]*>", page ) if attr( r, "n" ) == name ]
    act = re.search( r'<act [^>]*read="([^"]*)"', page )
    reads = act.group( 1 ).split( "," ) if act else []
    for s in skips:
        if serves( s, name ):
            on_act = "%s:%s-%s" % ( attr( s, "p" ), attr( s, "l" ), attr( s, "e" ) ) in reads
            return True, "a pointer row whose next= serves it (its range %s act read=)" % ( "on" if on_act else "not on" )
    return False, "neither a body on page 1 nor a pointer row whose next= serves it (skip=%r act=%r)" % (
        skips[ 0 ] if skips else None, act.group( 1 ) if act else None )


def read_page( path ):
    with open( path, encoding = "utf-8", errors = "replace" ) as fh:
        return re.sub( r"<!--.*?-->", "", fh.read(), flags = re.S )


def body_names( page ):
    names = []
    for r in re.findall( r"<(?:b|skip) [^>]*>", page ):
        n = attr( r, "n" )
        if n and n not in names:
            names.append( n )
    return names


def main( argv ):
    if len( argv ) < 3 or ( argv[ 2 ] == "--from" and len( argv ) != 4 ):
        print( "usage: honestcut.py FILE NAME [NAME...] | honestcut.py FILE --from REF" )
        return 2
    page = read_page( argv[ 1 ] )
    names = body_names( read_page( argv[ 3 ] ) ) if argv[ 2 ] == "--from" else argv[ 2: ]
    if not names:
        print( "vacuous: %s serves no body to check" % argv[ 3 ] )
        return 1
    bad = 0
    for name in names:
        ok, why = holds( page, name )
        print( "%s: %s" % ( name, why ) )
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit( main( sys.argv ) )
