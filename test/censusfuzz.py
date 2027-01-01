#!/usr/bin/env python3
"""censusfuzz.py — random source trees whose call sites are counted by the writer (#1138).

    python3 -I test/censusfuzz.py table [--trees N]             print the seed table: seed, files, calls, tree hash
    python3 -I test/censusfuzz.py check BIN TABLE               the gate: replay the committed table through BIN
    python3 -I test/censusfuzz.py sweep BIN FIRST COUNT [--keep DIR]
                                                                try new seeds by hand; a failing tree stays in DIR

ripwire says that every call reference ends in exactly one bucket, and `--pin-census=FILE` prints the balance as its
`# dispositions` line. A balance only proves that nothing was lost AFTER a call was seen. So the expected `calls=` here
comes from the writer: every shape below says how many call sites its text holds.

WHAT A TREE IS. 2 to 5 languages, a few library files that define a small set of names over and over (free functions and
methods, in several files and folders), and a few files whose functions call those names in random shapes. In four trees
of ten all languages share the same names, so a name also has definitions of the wrong language. The code only has to
parse; it does not have to run.

A tree is a pure function of its seed: random.Random( seed ) draws only through random(), whose sequence Python keeps
stable between versions (choice() and sample() carry no such promise). The committed table pins the tree hashes on top.

THE SHAPE TABLES. `@n` and `@m` are names from the pool, `@u` a name nothing defines, `@me` the function the line sits in,
`@C` a class that holds methods, `@R` a name bound by a renamed import, `@i` a fresh number, `@F` a fresh class. The number
beside a shape is how many calls it writes. A call here is a call by NAME: `f( x )( y )` calls `f` by name and then calls
the result, so it holds one. NOT_COUNTED lists the shapes ripwire does not take as a call today, with the reason.
"""
import collections
import concurrent.futures
import hashlib
import os
import pathlib
import random
import re
import shutil
import subprocess
import sys
import tempfile

ECMA = [
    ( "@n( x );", 1 ), ( "x.@n();", 1 ), ( "@n( @m( x ) );", 2 ), ( "@me( x );", 1 ), ( "@u( x );", 1 ), ( "@R( x );", 1 ),
    ( "x?.@n();", 1 ), ( "x.y.@n();", 1 ), ( "x.@n().@m();", 2 ), ( "@n( x )( x );", 1 ), ( "if( @n( x ) ) { @m( x ); }", 2 ),
    ( "const g@i = y => @n( y );", 1 ), ( "const g@i = function() { return @n( x ); };", 1 ), ( "function inner@i( y ) { return @n( y ); }", 1 ),
    ( "const o@i = { f: () => @n( x ) };", 1 ), ( "const s@i = `a ${ @n( x ) }`;", 1 ), ( "( () => @n( x ) )();", 1 ),
]
C_FAMILY = [
    ( "@n( x );", 1 ), ( "x->@n( 1 );", 1 ), ( "@n( @m( x ) );", 2 ), ( "@me( x );", 1 ), ( "@u( x );", 1 ), ( "return @n( x );", 1 ),
    ( "if( @n( x ) ) { @m( x ); }", 2 ), ( "int v@i = @n( x ) + @m( x );", 2 ), ( "while( @n( x ) ) { break; }", 1 ),
    ( "( void )@n( x );", 1 ), ( "x ? @n( x ) : @m( x );", 2 ),
]

# ext       the file extension
# free      a free function @n, or None where the language has none
# member    a class @C with the method @n, or None
# caller    ( opening, indent, closing ) of a function @me that takes x
# rename    ( line at the top of the file, calls in that line ): it makes @R stand for @n of the library file @L
# shapes    statements for a function body
# top       statements for the file level
LANGS = {
    "bash": dict( ext="sh",
        free="@n() {\n    x=1\n}\n", member=None,
        caller=( "@me() {\n", "    ", "}\n" ),
        rename=( "alias @R=@n", 1 ),
        shapes=[ ( "@n x", 1 ), ( "@me", 1 ), ( "@u x", 1 ), ( "@n x | @m", 2 ), ( "@n && @m", 2 ), ( "if @n; then @m; fi", 2 ), ( "( @n )", 1 ),
                 ( "r@i=$(@n x)", 1 ), ( "r@i=`@n`", 1 ), ( "r@i=\"a $(@n)\"", 1 ), ( "@n < /dev/null", 1 ), ( "@R x", 1 ) ],
        top=[ ( "@n 1", 1 ) ] ),
    "c": dict( ext="c",
        free="int @n( int x )\n{\n    return 1;\n}\n", member=None,
        caller=( "int @me( int x )\n{\n", "    ", "}\n" ),
        rename=( "#define @R @n", 0 ),
        shapes=C_FAMILY + [ ( "@R( x );", 1 ) ],
        top=[] ),
    "cpp": dict( ext="cpp",
        free="int @n( int x )\n{\n    return 1;\n}\n", member="struct @C\n{\n    int @n()\n    {\n        return 1;\n    }\n};\n",
        caller=( "int @me( auto x )\n{\n", "    ", "}\n" ),
        rename=( "namespace @R = other;", 0 ),
        shapes=C_FAMILY + [ ( "x.@n();", 1 ), ( "x->@n();", 1 ), ( "::@n( x );", 1 ), ( "@n<int>( x );", 1 ), ( "x.template @n<int>();", 1 ),
                            ( "x.@n().@m();", 2 ), ( "auto g@i = [ & ]( int y ) { return @n( y ); };", 1 ), ( "@R::@n( x );", 1 ) ],
        top=[ ( "static int V@i = @n( 1 );", 1 ) ] ),
    "csharp": dict( ext="cs",
        free=None, member="class @C\n{\n    public static int @n( int x )\n    {\n        return 1;\n    }\n}\n",
        caller=( "class @F\n{\n    int @me( dynamic x )\n    {\n", "        ", "    }\n}\n" ),
        rename=( "using @R = @C;", 0 ),
        shapes=[ ( "@n( x );", 1 ), ( "x.@n();", 1 ), ( "this.@n( x );", 1 ), ( "base.@n();", 1 ), ( "@C.@n( x );", 1 ), ( "@n( @m( x ) );", 2 ),
                 ( "@me( x );", 1 ), ( "@u( x );", 1 ), ( "x?.@n();", 1 ), ( "x.@n<int>();", 1 ), ( "@n<int>( x );", 1 ), ( "x.@n().@m();", 2 ),
                 ( "System.Func<int> g@i = () => @n( x );", 1 ), ( "int inner@i( int y ) { return @n( y ); }", 1 ), ( "var s@i = $\"a {@n( x )}\";", 1 ),
                 ( "@R.@n( x );", 1 ) ],
        top=[] ),
    "dart": dict( ext="dart",
        free="int @n( int x )\n{\n    return 1;\n}\n", member="class @C\n{\n    int @n()\n    {\n        return 1;\n    }\n}\n",
        caller=( "void @me( dynamic x )\n{\n", "    ", "}\n" ),
        rename=( "import '@L.dart' as @R;", 0 ),
        shapes=[ ( "@n( x );", 1 ), ( "x.@n();", 1 ), ( "x?.@n();", 1 ), ( "x..@n()..@m();", 2 ), ( "@n( @m( x ) );", 2 ), ( "@me( x );", 1 ), ( "@u( x );", 1 ),
                 ( "x.@n().@m();", 2 ), ( "await @n( x );", 1 ), ( "@n<int>( x );", 1 ), ( "if( @n( x ) > 0 ) { @m( x ); }", 2 ),
                 ( "var g@i = ( y ) => @n( y );", 1 ), ( "int inner@i( int y ) { return @n( y ); }", 1 ), ( "var s@i = 'a ${@n( x )}';", 1 ),
                 ( "@R.@n( x );", 1 ) ],
        top=[ ( "var V@i = @n( 1 );", 1 ) ] ),
    "elixir": dict( ext="ex",
        free=None, member="defmodule @C do\n  def @n(x) do\n    1\n  end\nend\n",
        caller=( "defmodule @F do\n  def @me(x) do\n", "    ", "  end\nend\n" ),
        rename=( "alias @C, as: @R", 0 ),
        shapes=[ ( "@n(x)", 1 ), ( "@n x", 1 ), ( "@C.@n(x)", 1 ), ( "x |> @n()", 1 ), ( "x |> @n() |> @m()", 2 ), ( "@n(@m(x))", 2 ), ( "@me(x)", 1 ), ( "@u(x)", 1 ),
                 ( "g@i = fn y -> @n(y) end", 1 ), ( "\"a #{@n(x)}\"", 1 ), ( "@R.@n(x)", 1 ) ],
        top=[] ),
    "go": dict( ext="go", head="package p\n\n",
        free="func @n( x int ) int {\n\treturn 1\n}\n", member="type @C struct{}\n\nfunc ( g @C ) @n() int {\n\treturn 1\n}\n",
        caller=( "func @me( x Any ) int {\n", "\t", "\treturn 0\n}\n" ),
        rename=( "import @R \"example.com/@L\"", 0 ),
        shapes=[ ( "@n( x )", 1 ), ( "x.@n()", 1 ), ( "x.y.@n()", 1 ), ( "x.@n().@m()", 2 ), ( "@n( @m( x ) )", 2 ), ( "@me( x )", 1 ), ( "@u( x )", 1 ),
                 ( "go @n( x )", 1 ), ( "defer @n( x )", 1 ), ( "if @n( x ) > 0 {\n\t@m( x )\n}", 2 ), ( "func() { @n( x ) }()", 1 ),
                 ( "g@i := func( y int ) int { return @n( y ) }\n_ = g@i", 1 ), ( "@R.@n( x )", 1 ) ],
        top=[ ( "var V@i = @n( 1 )", 1 ) ] ),
    "java": dict( ext="java",
        free=None, member="class @C\n{\n    static int @n( int x )\n    {\n        return 1;\n    }\n}\n",
        caller=( "class @F\n{\n    int @me( Object x )\n    {\n", "        ", "    }\n}\n" ),
        rename=( "import static kit.@C.@n;", 0 ),
        shapes=[ ( "@n( x );", 1 ), ( "x.@n();", 1 ), ( "this.@n( x );", 1 ), ( "super.@n();", 1 ), ( "@C.@n( x );", 1 ), ( "@n( @m( x ) );", 2 ), ( "@me( x );", 1 ),
                 ( "@u( x );", 1 ), ( "x.@n().@m();", 2 ), ( "x.<String>@n();", 1 ), ( "if( @n( x ) > 0 ) { @m( x ); }", 2 ), ( "Runnable g@i = () -> @n( x );", 1 ) ],
        top=[] ),
    "javascript": dict( ext="js",
        free="export function @n( x )\n{\n    return 1;\n}\n", member="export class @C\n{\n    @n()\n    {\n        return 1;\n    }\n}\n",
        caller=( "function @me( x )\n{\n", "    ", "}\n" ),
        rename=( "import { @n as @R } from './@L.js';", 0 ),
        shapes=ECMA,
        top=[ ( "@n( 1 );", 1 ), ( "const V@i = @n( 1 );", 1 ) ] ),
    "lua": dict( ext="lua",
        free="function @n( x )\n    return 1\nend\n", member="local @C = {}\n\nfunction @C.@n( x )\n    return 1\nend\n",
        caller=( "function @me( x )\n", "    ", "end\n" ),
        rename=( "local @R = require( \"@L\" )", 1 ),
        shapes=[ ( "@n( x )", 1 ), ( "x.@n()", 1 ), ( "x:@n()", 1 ), ( "x.y.@n()", 1 ), ( "x:@n():@m()", 2 ), ( "@n 'a'", 1 ), ( "@n {}", 1 ), ( "@n( @m( x ) )", 2 ),
                 ( "@me( x )", 1 ), ( "@u( x )", 1 ), ( "local g@i = function( y ) return @n( y ) end", 1 ), ( "local function inner@i( y ) return @n( y ) end", 1 ),
                 ( "@R.@n( x )", 1 ) ],
        top=[ ( "@n( 1 )", 1 ), ( "local V@i = @n( 1 )", 1 ) ] ),
    "objc": dict( ext="m",
        free="int @n( id x )\n{\n    return 1;\n}\n", member="@implementation @C\n- (int)@n\n{\n    return 1;\n}\n@end\n",
        caller=( "int @me( id x )\n{\n", "    ", "    return 0;\n}\n" ),
        rename=( "#define @R @n", 0 ),
        shapes=[ ( "[x @n];", 1 ), ( "[x @n:1];", 1 ), ( "[[x @n] @m];", 2 ), ( "@n( x );", 1 ), ( "@n( [x @m] );", 2 ), ( "@n( @m( x ) );", 2 ), ( "@me( x );", 1 ),
                 ( "@u( x );", 1 ), ( "int (^g@i)( int ) = ^( int y ) { return @n( y ); };", 1 ), ( "@R( x );", 1 ) ],
        top=[] ),
    "php": dict( ext="php", head="<?php\n",
        free="function @n( $x )\n{\n    return 1;\n}\n", member="class @C\n{\n    function @n()\n    {\n        return 1;\n    }\n}\n",
        caller=( "function @me( $x )\n{\n", "    ", "}\n" ),
        rename=( "use function Kit\\@n as @R;", 0 ),
        shapes=[ ( "@n( $x );", 1 ), ( "\\@n( $x );", 1 ), ( "$x->@n();", 1 ), ( "$x?->@n();", 1 ), ( "$x->y->@n();", 1 ), ( "$x->@n()->@m();", 2 ), ( "@C::@n( $x );", 1 ),
                 ( "$x::@n();", 1 ), ( "@n( @m( $x ) );", 2 ), ( "@me( $x );", 1 ), ( "@u( $x );", 1 ), ( "echo @n( $x );", 1 ),
                 ( "$g@i = function( $y ) { return @n( $y ); };", 1 ), ( "$g@i = fn( $y ) => @n( $y );", 1 ), ( "$s@i = \"a {$x->@n()}\";", 1 ), ( "@R( $x );", 1 ) ],
        top=[ ( "@n( 1 );", 1 ) ] ),
    "python": dict( ext="py",
        free="def @n(x):\n    return 1\n", member="class @C:\n    def @n(self):\n        return 1\n",
        caller=( "def @me(x):\n", "    ", "" ),
        rename=( "from @L import @n as @R", 0 ),
        shapes=[ ( "@n(x)", 1 ), ( "x.@n()", 1 ), ( "x.y.@n()", 1 ), ( "x.@n().@m()", 2 ), ( "@n(@m(x))", 2 ), ( "@n(*x, k=@m(x))", 2 ), ( "@n(x)[0]", 1 ), ( "@n(x)(x)", 1 ),
                 ( "@me(x)", 1 ), ( "@u(x)", 1 ), ( "if @n(x):\n    @m(x)", 2 ), ( "with @n(x) as w@i:\n    pass", 1 ), ( "r@i = [@n(e) for e in x]", 1 ),
                 ( "s@i = f\"a {@n(x)}\"", 1 ), ( "g@i = lambda y: @n(y)", 1 ), ( "def inner@i(y):\n    return @n(y)", 1 ),
                 ( "class K@i:\n    def go(self):\n        return self.@n()", 1 ), ( "@R(x)", 1 ) ],
        top=[ ( "@n(1)", 1 ), ( "V@i = @n(1)", 1 ) ] ),
    "ruby": dict( ext="rb",
        free="def @n(x)\n  1\nend\n", member="class @C\n  def @n\n    1\n  end\nend\n",
        caller=( "def @me(x)\n", "  ", "end\n" ),
        rename=( "@R = @C", 0 ),
        shapes=[ ( "@n(x)", 1 ), ( "@n x", 1 ), ( "x.@n", 1 ), ( "x.@n()", 1 ), ( "x&.@n", 1 ), ( "x.@n.@m", 2 ), ( "@C.@n(x)", 1 ), ( "@n(@m(x))", 2 ), ( "@me(x)", 1 ),
                 ( "@u(x)", 1 ), ( "@n(x) if @m(x)", 2 ), ( "\"a #{@n(x)}\"", 1 ), ( "g@i = ->(y) { @n(y) }", 1 ), ( "x.each { |e| @n(e) }", 2 ),
                 ( "x.each do |e|\n  e.@n\nend", 2 ), ( "@R.@n(x)", 1 ) ],
        top=[ ( "@n(1)", 1 ), ( "V@i = @n(1)", 1 ) ] ),
    "rust": dict( ext="rs",
        free="pub fn @n(x: i32) -> i32 {\n    1\n}\n", member="pub struct @C;\n\nimpl @C {\n    pub fn @n(&self) -> i32 {\n        1\n    }\n}\n",
        caller=( "fn @me(x: Any) {\n", "    ", "}\n" ),
        rename=( "use crate::@L::@n as @R;", 0 ),
        shapes=[ ( "@n(x);", 1 ), ( "x.@n();", 1 ), ( "x.y.@n();", 1 ), ( "x.@n().@m();", 2 ), ( "@C::@n(x);", 1 ), ( "self::@n(x);", 1 ), ( "@n(@m(x));", 2 ), ( "@me(x);", 1 ),
                 ( "@u(x);", 1 ), ( "@n(x)?;", 1 ), ( "@n::<i32>(x);", 1 ), ( "x.@n::<i32>();", 1 ), ( "if @n(x) > 0 { @m(x); }", 2 ),
                 ( "let g@i = |y: i32| @n(y);", 1 ), ( "fn inner@i(y: i32) -> i32 { @n(y) }", 1 ), ( "@R(x);", 1 ) ],
        top=[ ( "static V@i: i32 = @n(1);", 1 ) ] ),
    "swift": dict( ext="swift",
        free="func @n( _ x: Int ) -> Int {\n    return 1\n}\n", member="class @C {\n    func @n() -> Int {\n        return 1\n    }\n}\n",
        caller=( "func @me( _ x: Any ) {\n", "    ", "}\n" ),
        rename=( "typealias @R = @C", 0 ),
        shapes=[ ( "@n( x )", 1 ), ( "x.@n()", 1 ), ( "x?.@n()", 1 ), ( "x.@n().@m()", 2 ), ( "x.@n { 1 }", 1 ), ( "@n( @m( x ) )", 2 ), ( "@me( x )", 1 ), ( "@u( x )", 1 ),
                 ( "_ = try? @n( x )", 1 ), ( "if @n( x ) > 0 { @m( x ) }", 2 ), ( "let g@i = { ( y: Int ) in @n( y ) }", 1 ),
                 ( "func inner@i( _ y: Int ) -> Int { return @n( y ) }", 1 ), ( "let s@i = \"a \\(@n( x ))\"", 1 ), ( "@R.@n( x )", 1 ) ],
        top=[ ( "let V@i = @n( 1 )", 1 ) ] ),
    "typescript": dict( ext="ts",
        free="export function @n( x: any ): number\n{\n    return 1;\n}\n", member="export class @C\n{\n    @n(): number\n    {\n        return 1;\n    }\n}\n",
        caller=( "function @me( x: any ): void\n{\n", "    ", "}\n" ),
        rename=( "import { @n as @R } from './@L';", 0 ),
        shapes=ECMA + [ ( "@n<string>( x );", 1 ), ( "x!.@n();", 1 ), ( "( x as any ).@n();", 1 ) ],
        top=[ ( "@n( 1 );", 1 ) ] ),
}

# Calls by name that ripwire does not take as a call. They stay out of the random trees and are pinned one by one, so a
# change that starts to count one of them turns the gate red and moves the shape into the table above.
NOT_COUNTED = [
    ( "go", "@n[int]( x )", "parses like fs[ i ]( x ), an indexed value that is called; queries/go/tags.scm rejects the shape on purpose" ),
    ( "javascript", "x[ '@n' ]();", "the member is a string, not a name" ),
    ( "typescript", "x[ '@n' ]();", "the member is a string, not a name" ),
    ( "elixir", "x.@n()", "a call on a variable, not on a module" ),
]

POOL = ( "hopOne", "hopTwo", "hopSix", "hopTen" )
FOLDERS = ( "", "a", "b/c" )
GAUGES = ( "declined", "external", "unresolved" )
BUCKETS = ( "bound", "self", "external", "unresolved", "undefined", "other_root", "qualified_external", "declined", "file_scope", "unaccounted" )

Tree = collections.namedtuple( "Tree", "files calls names" )   # path -> text, language -> call sites, every pool name used


class Draw:
    """The few random choices the writer needs, all through random.random() — see the module comment."""

    def __init__( self, seed ):
        self.rng = random.Random( seed )

    def below( self, n ):
        return int( self.rng.random() * n )

    def between( self, low, high ):
        return low + self.below( high - low + 1 )

    def chance( self, p ):
        return self.rng.random() < p

    def pick( self, items ):
        return items[ self.below( len( items ) ) ]

    def some( self, items, count ):
        left, out = list( items ), []
        while left and len( out ) < count:
            out.append( left.pop( self.below( len( left ) ) ) )
        return out


def fill( text, values ):
    def one( match ):
        value = values[ match.group( 1 ) ]
        return str( value() if callable( value ) else value )
    return re.sub( r"@(me|[nmuiCFRL])(?![a-z])", one, text )


def indent( text, by ):
    return "".join( by + line + "\n" for line in text.split( "\n" ) )


def writeLanguage( draw, lang, names, files, calls ):
    spec = LANGS[ lang ]
    title = lang.capitalize()
    serial = [ 0 ]
    classes, libraries = [], []

    def fresh():
        serial[ 0 ] += 1
        return serial[ 0 ]

    def freshClass():
        classes.append( "Kit%s%d" % ( title, fresh() ) )
        return classes[ -1 ]

    def put( stem, text ):
        files[ os.path.join( draw.pick( FOLDERS ), stem + "." + spec[ "ext" ] ) ] = spec.get( "head", "" ) + text

    for f in range( draw.between( 1, 3 ) ):
        text = ""
        for name in draw.some( names, draw.between( 1, 3 ) ):
            form = draw.pick( [ spec[ k ] for k in ( "free", "member" ) if spec[ k ] ] )
            text += fill( form, dict( n=name, C=freshClass ) ) + "\n"
        libraries.append( "lib%d%s" % ( f, lang ) )
        put( libraries[ -1 ], text )

    for f in range( draw.between( 1, 3 ) ):
        renamed = "Alt%s%d" % ( title, fresh() )

        def values( me ):
            return dict( me=me, n=lambda: draw.pick( names ), m=lambda: draw.pick( names ), u="nowhere", i=fresh(), R=renamed, L=draw.pick( libraries ),
                         C=lambda: draw.pick( classes ) if classes else "Nobody", F="Use%s%d" % ( title, fresh() ) )

        line, sites = spec[ "rename" ]
        text = fill( line, values( "" ) ) + "\n\n"
        calls[ lang ] += sites
        opening, by, closing = spec[ "caller" ]
        for c in range( draw.between( 1, 3 ) ):
            v = values( draw.pick( names ) if draw.chance( 0.2 ) else "%scaller%d" % ( lang, fresh() ) )
            text += fill( opening, v )
            for s in range( draw.between( 1, 5 ) ):
                shape, sites = draw.pick( spec[ "shapes" ] )
                calls[ lang ] += sites
                text += indent( fill( shape, dict( v, i=fresh() ) ), by )
            text += fill( closing, v ) + "\n"
        if spec[ "top" ] and draw.chance( 0.4 ):
            shape, sites = draw.pick( spec[ "top" ] )
            calls[ lang ] += sites
            text += fill( shape, values( "" ) ) + "\n"
        put( "use%d%s" % ( f, lang ), text )


def makeTree( seed ):
    draw, files, calls, used = Draw( seed ), {}, collections.Counter(), []
    shared = draw.chance( 0.4 )
    for lang in draw.some( sorted( LANGS ), draw.between( 2, 5 ) ):
        names = POOL if shared else tuple( lang + n for n in POOL )
        used += [ n for n in names if n not in used ]
        writeLanguage( draw, lang, names, files, calls )
    return Tree( files, calls, used )


def treeHash( tree ):
    digest = hashlib.sha256()
    for path in sorted( tree.files ):
        digest.update( ( "%s\0%s\0" % ( path.replace( os.sep, "/" ), tree.files[ path ] ) ).encode() )
    return digest.hexdigest()[ :16 ]


def writeFiles( root, files ):
    for path, text in files.items():
        target = pathlib.Path( root, path )
        target.parent.mkdir( parents=True, exist_ok=True )
        target.write_bytes( text.encode() )


# ── the oracle ───────────────────────────────────────────────────────────────────────────────────────────────

def parseCensus( text ):
    """The `# dispositions` line as ( calls, buckets ), or ( None, {} )."""
    line = re.search( r"^# dispositions (.*)$", text, re.M )
    if line is None:
        return None, {}
    buckets = dict( ( k, int( v ) ) for k, v in re.findall( r"(\w+)=(\d+)", line.group( 1 ) ) )
    return buckets.pop( "calls", None ), buckets


def judgeCensus( calls, buckets, written ):
    """What is wrong with one census, given the call sites the writer put in the tree."""
    if calls is None:
        return [ "no '# dispositions' line" ]
    bad = [ "bucket %s is missing" % b for b in BUCKETS if b not in buckets ]
    if calls != written:
        bad.append( "calls=%d, the writer wrote %d" % ( calls, written ) )
    if sum( buckets.values() ) != calls:
        bad.append( "the buckets sum to %d of calls=%d" % ( sum( buckets.values() ), calls ) )
    bad += [ "%s=%d" % ( b, buckets[ b ] ) for b in ( "unaccounted", "file_scope" ) if buckets.get( b ) ]
    return bad


def judgeGauges( where, shown, buckets ):
    return [ "%s %s=%d, the census has %d" % ( where, g, n, buckets.get( g, 0 ) ) for g, n in shown.items() if n != buckets.get( g, 0 ) ]


def numberIn( text, pattern ):
    found = re.search( pattern, text )
    return int( found.group( 1 ) ) if found else 0


def runTree( binary, root, tree, askCallers ):
    """One tree through ripwire: ( findings, buckets )."""
    writeFiles( root, tree.files )
    run = lambda *args: subprocess.run( [ binary, ".", "--no-cache", *args ], cwd=root, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8" )
    censusPath = root + ".census"
    pathlib.Path( censusPath ).unlink( missing_ok=True )                    # `sweep --keep` leaves the last one here; a run that writes none must not read it
    done = run( "--pin-census=" + censusPath )
    census = open( censusPath, encoding="utf-8" ).read() if os.path.exists( censusPath ) else ""
    calls, buckets = parseCensus( census )
    bad = judgeCensus( calls, buckets, sum( tree.calls.values() ) )
    if done.returncode != 0:
        bad.append( "exit %d" % done.returncode )
    if "DISCLOSE" in done.stderr:
        bad.append( "stderr: " + done.stderr.strip().split( "\n" )[ 0 ] )
    header = re.findall( r"<!-- files=\d+ symbols=[^>]*-->", done.stdout )
    if len( header ) != 1:
        bad.append( "%d map headers" % len( header ) )
    else:
        bad += judgeGauges( "map header", dict( ( g, numberIn( header[ 0 ], r" %s=(\d+)" % g ) ) for g in GAUGES ), buckets )
    if askCallers:
        # every answer but a proven complete one ( set="exact" ) repeats the graph's unresolved gauge, and a declined
        # call belongs to one name only, so the answers of all names together hold every declined call
        declined = 0
        for name in tree.names:
            asked = run( "--callers=" + name )
            answer = re.search( r"<callers [^>]*>", asked.stdout )
            if "DISCLOSE" in asked.stderr:
                bad.append( "--callers=%s stderr: %s" % ( name, asked.stderr.strip().split( "\n" )[ 0 ] ) )
            if answer is None:
                bad.append( "--callers=%s has no answer, exit %d" % ( name, asked.returncode ) )
                continue
            missing = ' found="0"' in answer.group( 0 )                     # a name with no definition in the tree answers found="0" and exits 1
            if asked.returncode != int( missing ):
                bad.append( "--callers=%s exit %d" % ( name, asked.returncode ) )
            if not missing:
                if ' set="exact"' not in answer.group( 0 ):
                    bad += judgeGauges( "--callers=" + name, dict( unresolved=numberIn( answer.group( 0 ), r' graph_unresolved="(\d+)"' ) ), buckets )
                declined += numberIn( answer.group( 0 ), r' declined_calls="(\d+)"' )
        bad += judgeGauges( "all --callers answers", dict( declined=declined ), buckets )
    return bad, buckets


def runSeeds( binary, seeds, work, callersEvery ):
    """Run every seed; yields ( seed, tree, findings, buckets ) in seed order."""
    def one( job ):
        index, seed = job
        tree = makeTree( seed )
        root = os.path.join( work, "t%d" % seed )
        bad, buckets = runTree( binary, root, tree, index % callersEvery == 0 )
        if not bad:
            shutil.rmtree( root )
            os.remove( root + ".census" )
        return seed, tree, bad, buckets
    with concurrent.futures.ThreadPoolExecutor( min( 4, os.cpu_count() or 1 ) ) as pool:
        yield from pool.map( one, enumerate( seeds ) )


# ── the commands ─────────────────────────────────────────────────────────────────────────────────────────────

def tableRow( seed, tree ):
    return "%d\t%d\t%d\t%s" % ( seed, len( tree.files ), sum( tree.calls.values() ), treeHash( tree ) )


def commandTable( trees ):
    print( "# seed\tfiles\tcalls\ttree hash; written by `python3 -I test/censusfuzz.py table`" )
    for seed in range( trees ):
        print( tableRow( seed, makeTree( seed ) ) )
    return 0


def shapeTree( lang, shape ):
    """A library file and one caller that holds just this shape."""
    spec = LANGS[ lang ]
    v = dict( me="lonely", n="hopOne", m="hopTwo", u="nowhere", i=1, C="KitOne", F="UseOne", R="AltOne", L="lib" )
    opening, by, closing = spec[ "caller" ]
    head = spec.get( "head", "" )
    files = { "lib." + spec[ "ext" ]: head + fill( spec[ "free" ] or spec[ "member" ], v ), "use." + spec[ "ext" ]: head + fill( opening, v ) + indent( fill( shape, v ), by ) + fill( closing, v ) }
    return Tree( files, collections.Counter(), [ "hopOne" ] )


def commandCheck( binary, tablePath ):
    failed = [ 0 ]

    def report( good, text ):
        print( "  %s  %s" % ( "PASS" if good else "FAIL", text ) )
        failed[ 0 ] += not good

    rows = [ line for line in open( tablePath, encoding="utf-8" ).read().split( "\n" ) if line and not line.startswith( "#" ) ]
    seeds = [ int( row.split( "\t" )[ 0 ] ) for row in rows ]

    print( "=== (A) the committed table: same seeds, same trees ===" )
    stale = [ row for seed, row in zip( seeds, rows ) if tableRow( seed, makeTree( seed ) ) != row ]
    report( not stale, "%d trees match their committed file count, call count and hash" % len( rows ) if not stale
            else "%d of %d trees differ from the table, first: %s" % ( len( stale ), len( rows ), stale[ 0 ].replace( "\t", " " ) ) )

    print( "=== (B) conservation: every call the writer wrote ends in one bucket ===" )
    calls, total, wrong = collections.Counter(), collections.Counter(), 0
    with tempfile.TemporaryDirectory( prefix="censusfuzz." ) as work:
        for seed, tree, bad, buckets in runSeeds( binary, seeds, work, 8 ):
            calls.update( tree.calls )
            total.update( buckets )
            wrong += bool( bad )
            if bad and wrong <= 10:
                print( "        seed %d (%s): %s" % ( seed, " ".join( sorted( tree.calls ) ), "; ".join( bad[ :4 ] ) ) )
        written = sum( calls.values() )
        report( not wrong, "%d trees, %d call sites: calls=, the buckets, stderr, the map header and the --callers gauges agree" % ( len( seeds ), written ) if not wrong
                else "%d of %d trees break the balance" % ( wrong, len( seeds ) ) )

        print( "=== (C) premise: the trees reach what they claim to test ===" )
        report( len( seeds ) >= 100 and written >= 5000, "%d trees and %d call sites (at least 100 and 5000)" % ( len( seeds ), written ) )
        quiet = [ lang for lang in LANGS if calls[ lang ] < 100 ]
        report( not quiet, "all %d languages wrote at least 100 call sites" % len( LANGS ) if not quiet else "too few call sites in: " + " ".join( quiet ) )
        for bucket in ( "bound", "self", "external", "unresolved", "undefined", "qualified_external", "declined" ):
            report( total[ bucket ] > 0, "the trees reach %s (%d calls)" % ( bucket, total[ bucket ] ) )

        print( "=== (D) known gaps: calls by name that are not counted today ===" )
        for index, ( lang, shape, why ) in enumerate( NOT_COUNTED ):
            bad, buckets = runTree( binary, os.path.join( work, "gap%d" % index ), shapeTree( lang, shape ), False )
            report( not bad, "%s `%s` counts 0 calls: %s" % ( lang, shape, why ) if not bad else "%s `%s`: %s" % ( lang, shape, "; ".join( bad ) ) )

    print( "=== (E) the oracle can fail ===" )
    good = dict( ( b, 0 ) for b in BUCKETS )
    good.update( bound=3, undefined=2 )
    report( judgeCensus( 5, good, 5 ) == [], "a balanced census is accepted" )
    for what, count, buckets, wrote in (
            ( "a call that was never seen", 5, good, 6 ),
            ( "a bucket counted twice", 5, dict( good, undefined=4 ), 5 ),
            ( "a call in no bucket", 5, dict( good, undefined=1 ), 5 ),
            ( "an unaccounted call", 5, dict( good, undefined=1, unaccounted=1 ), 5 ),
            ( "a census without unaccounted=", 5, dict( ( b, n ) for b, n in good.items() if b != "unaccounted" ), 5 ),
            ( "a missing census", None, {}, 0 ) ):
        report( judgeCensus( count, buckets, wrote ) != [], what + " is refused" )
    report( judgeGauges( "header", dict( declined=1 ), good ) != [], "a gauge that differs from its bucket is refused" )

    print( "ALL PASS" if not failed[ 0 ] else "FAILURES: %d" % failed[ 0 ] )
    return 1 if failed[ 0 ] else 0


def commandSweep( binary, first, count, keep ):
    keep = os.path.abspath( keep or tempfile.mkdtemp( prefix="censusfuzz." ) )
    os.makedirs( keep, exist_ok=True )
    wrong = sites = 0
    for seed, tree, bad, _ in runSeeds( binary, range( first, first + count ), keep, 8 ):
        sites += sum( tree.calls.values() )
        wrong += bool( bad )
        if bad:
            print( "seed %d (%s): %s" % ( seed, " ".join( sorted( tree.calls ) ), "; ".join( bad ) ) )
    print( "%d trees, %d call sites, %d trees with findings%s" % ( count, sites, wrong, ", kept in " + keep if wrong else "" ) )
    if not os.listdir( keep ):
        os.rmdir( keep )
    return 1 if wrong or not count else 0


def main( args ):
    keep, trees = None, 120
    if "--keep" in args:
        at = args.index( "--keep" )
        keep = args[ at + 1 ]
        del args[ at : at + 2 ]
    if "--trees" in args:
        at = args.index( "--trees" )
        trees = int( args[ at + 1 ] )
        del args[ at : at + 2 ]
    if args == [ "table" ]:
        return commandTable( trees )
    if len( args ) == 3 and args[ 0 ] == "check":
        return commandCheck( os.path.abspath( args[ 1 ] ), args[ 2 ] )
    if len( args ) == 4 and args[ 0 ] == "sweep":
        return commandSweep( os.path.abspath( args[ 1 ] ), int( args[ 2 ] ), int( args[ 3 ] ), keep )
    print( __doc__, file=sys.stderr )
    return 2


if __name__ == "__main__":
    sys.exit( main( sys.argv[ 1: ] ) )
