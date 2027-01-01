#!/usr/bin/env bash
# gogroupextentcheck.sh: a name declared in a Go `const ( … )` or `type ( … )` group spans its own spec, not the group.
#
# WHY. queries/go/tags.scm gave such a constant, struct or interface the whole declaration as its role node. Every name then had
# the group as its body: --at inside the first struct named the group's LAST type, and each name's lexical row held the words of
# all the others, so the cache and the memory grew with the square of the group. golang/go's src/syscall (300 files, 5.2 MB) took
# a 272 MB cache. `var ( … )` already used the spec.
#
# ARMS (fixtures written to a temp dir)
#   K  the map keeps every name and its kind, in a group and outside one, with a comment after the keyword too
#   A  --at on a line inside a grouped struct, interface or constant names that one alone
#   L  a declaration without parentheses still starts at its keyword (a line break or a comment after it changes nothing)
#   S  cache size: 1,600 names in one group cost about 4 times what 400 do (16 times before), for const, struct and interface;
#      the `var ( … )` group is the control
#   W  a warm run equals the --no-cache run
#
# Usage: bash test/gogroupextentcheck.sh [BIN]   (BIN defaults to $RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
echo "gogroupextentcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "FAIL: no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

mkdir -p "$TMP/fx"
cat >"$TMP/fx/g.go" <<'GO'
package g

const /* why */ loneNoted = 1

const lonePlain = 2

const (
	// groupA is the first.
	groupA = iota
	groupB // the second
	groupC = "three"
)

type /* why */ LoneNoted struct{ a int }

type /* why */ FaceNoted interface{ Noted() }

type LonePlain struct {
	a int
}

type LoneFace interface {
	Lone()
}

type (
	// BoxA is the first.
	BoxA struct {
		one LonePlain
	}
	FaceB interface {
		Two()
	}
	Named int
	BoxC struct {
		three LonePlain
	}
)

func local() {
	type (
		innerA struct {
			four int
		}
		innerB struct{ five int }
	)
}

type
LoneBroken struct {
	six int
}
const (
	// soloGrouped is alone in its parentheses.
	soloGrouped = 7
)

const (
	bareFirst = 8
	bareNext  = 9
)

const /* group */ (
	notedFirst = 10
	notedNext  = 11
)

type (
	BareStruct struct {
		eight int
	}
	BareFace interface {
		Nine()
	}
)

type /* group */ (
	BareLead interface {
		Ten()
	}
	BareTail int
)
GO

# run ARGS... -> stdout in $OUT; a non-zero exit or an empty answer is a FAIL, never an absence
OUT=""
run(){
    OUT="$( cd "$TMP" && "$BIN" fx "$@" 2>"$TMP/err" )"
    local rc=$?
    if [ "$rc" -ne 0 ] || [ -z "$OUT" ]; then
        no "$* exited rc=$rc / empty output: $( head -c 300 "$TMP/err" )"
        return 1
    fi
    return 0
}

echo "== K names and kinds"
if run --no-cache; then
    for row in var:loneNoted var:lonePlain var:groupA var:groupB var:groupC var:soloGrouped var:bareFirst var:bareNext var:notedFirst var:notedNext struct:LoneNoted iface:FaceNoted struct:LonePlain iface:LoneFace \
               struct:BoxA iface:FaceB type:Named struct:BoxC struct:innerA struct:innerB struct:LoneBroken struct:BareStruct iface:BareFace iface:BareLead type:BareTail; do
        n="$( printf '%s' "$OUT" | grep -o "<s t=\"[a-z]*\" n=\"${row#*:}\"" )"
        if [ "$n" = "<s t=\"${row%%:*}\" n=\"${row#*:}\"" ]; then ok "K ${row#*:} is one ${row%%:*}"; else no "K ${row#*:}: '$n' (want one ${row%%:*} row)"; fi
    done
fi

# lineOf TEXT -> the fixture line that holds it
lineOf(){ grep -nF -- "$1" "$TMP/fx/g.go" | head -1 | cut -d: -f1; }
# at TEXT WANT: the symbols --at chains on that line, as "name:first-last"
at(){
    local line got
    line="$( lineOf "$1" )"
    run --no-cache --at="g.go:$line" || return 0
    got="$( printf '%s' "$OUT" | grep -o '<s n="[^"]*" t="[a-z]*" l="[0-9]*"\( el="[0-9]*"\)\{0,1\}' | sed -E 's/<s n="([^"]*)" t="[a-z]*" l="([0-9]*)"( el="([0-9]*)")?/\1:\2-\4/' | tr '\n' ' ' )"
    if [ "${got% }" = "$2" ]; then ok "$3 line $line: $2"; else no "$3 line $line: '${got% }' (want '$2')"; fi
}
echo "== A a grouped name owns its own lines"
at "one LonePlain"   "BoxA:$( lineOf 'BoxA struct' )-$(( $( lineOf 'one LonePlain' ) + 1 ))"     "A first struct of the group,"
at "three LonePlain" "BoxC:$( lineOf 'BoxC struct' )-$(( $( lineOf 'three LonePlain' ) + 1 ))"   "A last struct of the group,"
at "groupA = iota"   "groupA:$( lineOf 'groupA = iota' )-$( lineOf 'groupA = iota' )"                                       "A the first grouped constant, under its comment,"
at "// the second"   "groupB:$( lineOf 'groupB' )-$( lineOf 'groupB' )"                                              "A a grouped constant,"
at 'soloGrouped = '  "soloGrouped:$( lineOf 'soloGrouped = ' )-$( lineOf 'soloGrouped = ' )"                                 "A a group of one,"
at 'groupC = '       "groupC:$( lineOf 'groupC' )-$( lineOf 'groupC' )"                                              "A the last grouped constant,"

at 'bareFirst = '    "bareFirst:$( lineOf 'bareFirst = ' )-$( lineOf 'bareFirst = ' )"                                       "A the first grouped constant, with no comment before it,"
at 'bareNext '       "bareNext:$( lineOf 'bareNext ' )-$( lineOf 'bareNext ' )"                                           "A the constant after it,"
at 'notedNext '      "notedNext:$( lineOf 'notedNext ' )-$( lineOf 'notedNext ' )"                                        "A a constant of a group with a comment before its parenthesis,"
at 'Nine()'          "BareFace:$( lineOf 'BareFace interface' )-$(( $( lineOf 'Nine()' ) + 1 )) Nine:$( lineOf 'Nine()' )-$( lineOf 'Nine()' )" "A an interface after a struct with no comment before it,"
at 'BareTail int'    "BareTail:$( lineOf 'BareTail int' )-$( lineOf 'BareTail int' )"                                         "A a type of a group with a comment before its parenthesis,"

echo "== L a lone declaration keeps its keyword"
if run --no-cache --match='(type_declaration) @d'; then   # the parse is the one the arms below assume
    if printf '%s' "$OUT" | grep -q 'hits="9"'; then ok "L0 nine type declarations parsed"; else no "L0 the fixture does not parse into nine type declarations: $( printf '%s' "$OUT" | grep -o 'hits="[0-9]*"' )"; fi
fi
at "six int" "LoneBroken:$( lineOf 'LoneBroken' )-$(( $( lineOf 'six int' ) + 1 ))" "L a type named on the line after its keyword,"
for lone in "lonePlain:const lonePlain = 2" "LonePlain:type LonePlain struct" "LoneFace:type LoneFace interface" \
            "loneNoted:const /* why */ loneNoted = 1" "LoneNoted:type /* why */ LoneNoted struct" "FaceNoted:type /* why */ FaceNoted interface"; do
    if run --no-cache --pack-signatures --top-k=1000; then
        if printf '%s' "$OUT" | grep -qF -- "${lone#*:}"; then ok "L ${lone%%:*}: its signature starts at the keyword"; else no "L ${lone%%:*}: no signature '${lone#*:}'"; fi
    fi
done

# cacheOf KIND N -> bytes of the cache of one generated file whose single group holds N names
cacheOf(){
    rm -rf "$TMP/gen" "$TMP/cache"; mkdir -p "$TMP/gen" "$TMP/cache"
    awk -v kind="$1" -v n="$2" 'BEGIN {
        print "package p\n"
        print ( kind == "const" || kind == "var" ? kind : "type" ) " ("
        for( i = 0; i < n; ++i )
        {
            if( kind == "const" || kind == "var" ) { printf "\tname%d = %d\n", i, i }
            else if( kind == "struct" )            { printf "\tname%d struct{ field%d int }\n", i, i }
            else                                   { printf "\tname%d interface{ Method%d() }\n", i, i }
        }
        print ")"
    }' >"$TMP/gen/g.go"
    ( cd "$TMP" && RIPWIRE_CACHE_DIR="$TMP/cache" "$BIN" gen >/dev/null 2>"$TMP/err" ) || { echo 0; return; }
    find "$TMP/cache" -name '*.bin' -size +0c -exec wc -c {} + | awk '$2 != "total" { s += $1 } END { print s + 0 }'
}
echo "== S cache size grows with the group, not with its square"
for kind in var const struct interface; do
    small="$( cacheOf "$kind" 400 )"; large="$( cacheOf "$kind" 1600 )"
    if [ "$small" -lt 10000 ] || [ "$large" -lt 10000 ]; then no "S $kind: no cache was written ($small / $large bytes): $( head -c 300 "$TMP/err" )"; continue; fi
    if [ "$large" -lt $(( small * 7 )) ]; then ok "S $kind group: 400 names $small bytes, 1600 names $large"; else no "S $kind group: 400 names $small bytes, 1600 names $large (over 7 times; linear is 4)"; fi
done

echo "== W warm equals cold"
mkdir -p "$TMP/warm"; export RIPWIRE_CACHE_DIR="$TMP/warm"
if run --no-cache; then
    cold="$OUT"
    if run && run; then
        if [ "$OUT" = "$cold" ]; then ok "W warm map equals the --no-cache map"; else no "W warm map differs from the --no-cache map"; fi
    fi
fi

if [ "$fail" = 0 ]; then echo "ALL PASS"; exit 0; fi
echo "FAILED"; exit 1
