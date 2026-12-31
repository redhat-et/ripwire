#!/usr/bin/env bash
# utf8namecheck.sh — a file NAME that is not valid UTF-8 keeps every output well-formed, and its file findable.
#
# On Linux a file name is bytes: `f\xff.c` is legal, and paths ride in almost every answer. One such byte
# escaped raw makes an XML or JSON parser reject the whole answer, not one row. test/utf8scrubcheck.sh covers
# invalid bytes in file CONTENT; this gate covers them in a NAME, through the CLI and MCP.
#
# The tree holds four such names (a lone 0xFF, a Latin-1 directory, a truncated sequence, an encoded surrogate),
# each file with one function that calls another, plus use.c, which includes one of them, and one skipped file.
# It is built twice: as a plain directory and as a git repository (the two ways ripwire lists files).
#
#   (P) premise   — the crawl indexed all five files. A filesystem or git setting that drops the names would
#                   otherwise pass every other arm.
#   (X) XML verbs — exit 0, xmllint-clean, valid UTF-8, and the scrubbed name is in the answer.
#   (J) JSON      — --json, the cc.json export and one MCP tools/call: each parses, with U+FFFD in the name.
#   (H) --report and --html — valid UTF-8, the names are there; the page draws no xmllint complaint that the same
#                   page with ordinary names does not, and its FILES literal parses.
#   (R) reach     — --impact= on the RAW name finds the file and its importer.
#   (G) known gap — --impact= on the SCRUBBED spelling an answer printed (`f?.c`) finds nothing: found="0", exit 1.
#
# macOS refuses such names; there the gate prints one SKIP line and exits 0, once the binary has answered --version.
#
# Usage:  test/utf8namecheck.sh   [ RIPWIRE_BIN=path/to/ripwire ]

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "xmllint required"; exit 2; }
command -v iconv   >/dev/null 2>&1 || { echo "iconv required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
command -v git     >/dev/null 2>&1 || { echo "git required"; exit 2; }
# Before the SKIP below, so a binary that does not run fails here on macOS too.
"$BIN" --version >/dev/null 2>&1 || { echo "utf8namecheck: BIN=$BIN does not run"; exit 2; }

# ── fixture: names are bytes, so python writes them; exit 3 = this filesystem refuses the names ──────
# "plain" writes the same tree under ordinary names: the control for --html, whose page xmllint faults anyway.
mktree() {
    python3 - "$@" <<'EOF'
import errno, os, sys
root = os.fsencode( sys.argv[1] )
tree = {
    b'f\xff.c':            b'static int helper_c( int x ) { return x + 1; }\nint caller_c( int x ) { return helper_c( x ); }\n',
    b'dir\xe9/g.py':       b'def helper_py(x):\n    return x + 1\n\n\ndef caller_py(x):\n    return helper_py(x)\n',
    b'\xc3.ts':            b'export function helper_ts(x: number): number { return x + 1; }\n'
                           b'export function caller_ts(x: number): number { return helper_ts(x); }\n',
    b'ok\xed\xa0\x80.rs':  b'pub fn helper_rs(x: i32) -> i32 { x + 1 }\npub fn caller_rs(x: i32) -> i32 { helper_rs(x) }\n',
    b'use.c':              b'#include "f\xff.c"\nint use_c( int x ) { return caller_c( x ); }\n',
    b'sk\xff.zzz':         b'no language here\n',
}
plain = sys.argv[2:] == [ 'plain' ]
for name, body in tree.items():
    if plain:
        name = bytes( b if b < 0x80 else ord( 'x' ) for b in name )
        body = bytes( b if b < 0x80 else ord( 'x' ) for b in body )
    path = os.path.join( root, name )
    try:
        os.makedirs( os.path.dirname( path ), exist_ok=True )
        with open( path, 'wb' ) as f:
            f.write( body )
    except OSError as e:
        sys.exit( 3 if e.errno in ( errno.EILSEQ, errno.EINVAL ) else 1 )
EOF
}
mkdir "$TMP/plain" "$TMP/git" "$TMP/control"
mktree "$TMP/plain"; rc=$?
if [ "$rc" -eq 3 ]; then echo "  SKIP  this filesystem refuses file names that are not valid UTF-8"; exit 0; fi
[ "$rc" -eq 0 ] && mktree "$TMP/git" && mktree "$TMP/control" plain || { echo "could not write the fixture"; exit 2; }
git -C "$TMP/git" init -q && git -C "$TMP/git" -c core.quotepath=false add -A \
    && git -C "$TMP/git" -c user.name=t -c user.email=t@example.com -c commit.gpgsign=false commit -qm fixture \
    || { echo "could not commit the fixture"; exit 2; }
RAW="$( printf 'f\xff.c' )"
echo "utf8namecheck: BIN=$BIN"

utf8_ok() { iconv -f UTF-8 -t UTF-8 <"$1" >/dev/null 2>&1; }

# run OUT ARGS… — stdout to OUT; the exit status is ripwire's own.
run() { local out="$1"; shift; "$BIN" "$@" --no-cache >"$out" 2>"$TMP/err"; }

# xml LABEL NEEDLE ARGS… — one XML verb: status, well-formedness, encoding, and the scrubbed name it must print.
xml() {
    local label="$1" needle="$2" rc; shift 2
    run "$TMP/out" "$@"; rc=$?
    if [ "$rc" -ne 0 ]; then no "$label: exit $rc: $( head -c 200 "$TMP/err" )"; return; fi
    if ! xmllint --noout "$TMP/out" 2>"$TMP/lint"; then no "$label: xmllint: $( head -1 "$TMP/lint" | cat -v )"; return; fi
    if ! utf8_ok "$TMP/out"; then no "$label: the output is not valid UTF-8"; return; fi
    if ! grep -qF -- "$needle" "$TMP/out"; then no "$label: '$needle' is not in the answer"; return; fi
    ok "$label: well-formed, and names $needle"
}

# json LABEL FILE NEEDLE — FILE parses as JSON, strictly as UTF-8, and a string value or key in it holds NEEDLE.
json() {
    if python3 - "$2" "$3" >"$TMP/json" 2>&1 <<'EOF'
import json, sys
text = open( sys.argv[1], 'rb' ).read().decode( 'utf-8' )
want = sys.argv[2].encode().decode( 'unicode_escape' )
def strings( v ):
    if isinstance( v, dict ):
        for k, x in v.items():
            yield k
            yield from strings( x )
    elif isinstance( v, list ):
        for x in v:
            yield from strings( x )
    elif isinstance( v, str ):
        yield v
sys.exit( 0 if any( want in s for s in strings( json.loads( text ) ) ) else 'name not found' )
EOF
    then ok "$1: parses, and names $3"
    else no "$1: $( tail -1 "$TMP/json" )"
    fi
}

# xmllint knows no HTML5 (<canvas>) and reads tags inside script strings, so it faults every page and exits 0.
# lint_kinds FILE — its complaints without file and line, for comparing two pages.
lint_kinds() { xmllint --html --noout "$1" 2>&1 | grep -E '(error|warning) : ' | sed 's/^.*HTML parser/HTML parser/'; }
run "$TMP/control.html" "$TMP/control" --html || { echo "could not write the control page"; exit 2; }
lint_kinds "$TMP/control.html" >"$TMP/control.kinds"

for tree in plain git; do
    D="$TMP/$tree"
    echo; echo "=== $tree directory ==="

    # (P)
    run "$TMP/map" "$D"
    if grep -qF '<!-- files=5 ' "$TMP/map"; then ok "premise: all 5 source files are indexed"
    else no "premise: want files=5, got '$( grep -oE 'files=[0-9]+ ' "$TMP/map" | head -1 )'"; fi

    # (X)
    for name in 'f?.c' 'dir?/g.py' '"?.ts"' 'ok???.rs'; do xml "map" "$name" "$D"; done
    xml "--for"     'f?.c'      "$D" --for=caller_c
    xml "--callers" 'dir?/g.py' "$D" --callers=helper_py
    xml "--deps"    'f?.c'      "$D" --deps
    xml "--grep"    'ok???.rs'  "$D" --grep=helper_rs
    xml "--skipped" 'sk?.zzz'   "$D" --skipped

    # (J)
    for spec in 'map --json|f\ufffd.c|--json' '--callers --json|dir\ufffd/g.py|--callers=helper_py --json' 'cc.json export|f\ufffd.c|--export=cc.json'; do
        IFS='|' read -r label needle args <<<"$spec"
        # shellcheck disable=SC2086 -- args is a list of flags
        if run "$TMP/j" "$D" $args; then json "$label" "$TMP/j" "$needle"
        else no "$label: ripwire failed: $( head -c 200 "$TMP/err" )"; fi
    done
    printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_symbol","arguments":{"path":"'"$D"'","symbol":"helper_c"}}}' \
        | "$BIN" --mcp >"$TMP/mcp" 2>"$TMP/err" || no "MCP: ripwire failed: $( head -c 200 "$TMP/err" )"
    tail -1 "$TMP/mcp" >"$TMP/mcp1"
    json "MCP find_symbol, the envelope" "$TMP/mcp1" 'helper_c'
    python3 -c 'import json,sys; sys.stdout.buffer.write( json.load( open( sys.argv[1], encoding="utf-8" ) )["result"]["content"][0]["text"].encode() )' \
        "$TMP/mcp1" >"$TMP/mcp2" 2>/dev/null
    json "MCP find_symbol, the answer" "$TMP/mcp2" 'f\ufffd.c'

    # (H)
    if run "$TMP/md" "$D" --report && utf8_ok "$TMP/md" && grep -qF '`helper_c` (f?.c:1)' "$TMP/md"; then ok "--report: valid UTF-8, and names f?.c"
    else no "--report: failed, not valid UTF-8, or without f?.c"; fi
    if run "$TMP/html" "$D" --html && utf8_ok "$TMP/html"; then ok "--html: valid UTF-8"
    else no "--html: failed, or not valid UTF-8"; fi
    lint_kinds "$TMP/html" >"$TMP/kinds"
    if [ -s "$TMP/control.kinds" ] && cmp -s "$TMP/control.kinds" "$TMP/kinds"; then ok "--html: xmllint reports what it reports on the page with ordinary names"
    else no "--html: xmllint reports something the page with ordinary names does not have"; fi
    python3 -c 'import re,sys; t = open( sys.argv[1], "rb" ).read().decode( "utf-8" ); sys.stdout.buffer.write( re.search( r"const FILES = (\[.*?\n?\]);", t, re.S ).group( 1 ).encode() )' \
        "$TMP/html" >"$TMP/files" 2>/dev/null
    json "--html, the FILES literal" "$TMP/files" 'f\ufffd.c'

    # (R)
    xml "--impact on the raw name" 'selector="file" file="f?.c" importers="1"' "$D" "--impact=$RAW"

    # (G) pinned: when a selector learns to match the spelling an answer printed, this arm goes red — flip it.
    run "$TMP/out" "$D" '--impact=f?.c'; rc=$?
    if [ "$rc" -eq 1 ] && xmllint --noout "$TMP/out" 2>/dev/null && grep -qF 'of="f?.c" found="0"' "$TMP/out"; then
        ok "known gap: --impact on the scrubbed spelling f?.c finds nothing (found=\"0\", exit 1)"
    else no "known gap: --impact=f?.c changed (exit $rc): $( tail -c 200 "$TMP/out" )"; fi
done

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; else echo "SOME CHECKS FAILED"; exit 1; fi
