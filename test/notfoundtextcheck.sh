#!/usr/bin/env bash
# notfoundtextcheck.sh — BX2 FIX 9: a found="0" answer of --callers / --uses / --impact still carries the selector's
# plain-text occurrences, labelled as TEXT, never as calls (verbs_navigate.h notFoundTextEvidence, selectorrefuse.h
# writeNotFoundAnswer; lane BS1's fastify-02 shape, results/BS1_BLINDSPOT_1118).
#
#   test/notfoundtextcheck.sh [BIN]        # BIN defaults to $RIPWIRE_BIN, then build/ripwire; BASE_BIN= adds the [N-OFF] parent compares
#
# X2 INLINE-GUARD 3b ([R] arms below): a --callers / --defs selector that names an indexed FILE, or a receiver spelling
# ((*T).m, pkg.(*T).m, T.m()), is answered in the same call (src/selectorrecover.h); RIPWIRE_NOTFOUND_RECOVER=0 is today's page.
#
# fastify keys a reply property with `kReplyHijacked: Symbol( … )`, an object-literal data property and not a definition, so
# every graph verb answered found="0" and nothing else, while the two files that read and write reply[kReplyHijacked] were one
# --grep away. The not-found answer now adds text_hits= (whole-word lines) and text_files= on its root, one <text p=FILE:LINE
# n=> row per file (its first line, its count; at most 20 rows), and next="--grep=NAME". The graph's claim is unchanged:
# found="0", the exit status 1, and the legend says the rows are text, not calls or uses.
#
# Arm classes: [P] positive — RED on the parent binary; [N] near miss — must stay byte-for-byte the old answer; [C] control.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
fail=0
# every verdict is an if/else: a failed write of a PASS line must never print FAIL for an arm that passed (gateexitcheck G2)
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
has(){ if printf '%s' "$1" | grep -qF -- "$2"; then ok "$3"; else no "$3 — missing: $2"; fi; }
hasnt(){ if printf '%s' "$1" | grep -qF -- "$2"; then no "$3 — present: $2"; else ok "$3"; fi; }
body(){ printf '%s' "$1" | sed 's/^.*-->//'; }

echo "notfoundtextcheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" notfoundtextcheck   # a binary that cannot run fails every arm: stop before them

# ── the corpus, written here ─────────────────────────────────────────────────────────────────────────────────────────
# lib/symbols.js  exports the key as an object-literal property (no definition of the name).
# lib/reply.js    writes reply[kKeyHijacked] twice; lib/wrap.js reads it once; lib/other.js names only kKeyHijackedExtra.
mkdir -p "$DIR/lib"
printf "'use strict'\nmodule.exports = {\n  kKeyHijacked: Symbol('k.hijacked')\n}\n" >"$DIR/lib/symbols.js"
printf "'use strict'\nconst { kKeyHijacked } = require('./symbols')\nfunction hijack (reply) {\n  reply[kKeyHijacked] = true\n}\nfunction reset (reply) {\n  reply[kKeyHijacked] = false\n}\nmodule.exports = { hijack, reset }\n" >"$DIR/lib/reply.js"
printf "'use strict'\nconst { kKeyHijacked } = require('./symbols')\nfunction wrap (reply) {\n  if (reply[kKeyHijacked]) return\n}\nmodule.exports = { wrap }\n" >"$DIR/lib/wrap.js"
printf "'use strict'\nconst kKeyHijackedExtra = 1\nmodule.exports = { kKeyHijackedExtra }\n" >"$DIR/lib/other.js"
cd "$DIR" || exit 1
export TMPDIR="$DIR/tmp"; mkdir -p "$TMPDIR"
rw(){ "$BIN" "$@" 2>/dev/null; }

echo "[P] the not-found answer carries its text evidence"
for v in callers uses impact; do
    a="$( rw . --$v=kKeyHijacked )"; rc=$?
    b="$( body "$a" )"
    has "$b" 'found="0"' "[C-$v] --$v=kKeyHijacked still answers found=\"0\""
    if [ "$rc" -eq 1 ]; then ok "[C-$v] exit status stays 1 (a refusal)"; else no "[C-$v] exit status $rc, expected 1"; fi
    has "$b" 'text_hits="' "[P-$v] text_hits= rides the root"
    has "$b" '<text p="lib/reply.js:2" n="3"/>' "[P-$v] reply.js: first line 2, three lines"
    has "$b" '<text p="lib/wrap.js:' "[P-$v] wrap.js is named"
    has "$b" 'next="--grep=kKeyHijacked"' "[P-$v] next= runs the grep"
    hasnt "$b" 'other.js' "[N-$v] a longer identifier is not a whole-word occurrence"
    has "$a" 'PLAIN TEXT' "[P-$v] the legend labels the rows as text, not calls"
done
a="$( rw . --callers=kKeyHijacked --json )"
has "$a" '"text_hits":' "[P-json] the JSON dialect carries text_hits"

a="$( body "$( rw . --callers=Reply.kKeyHijacked )" )"
hasnt "$a" 'text_hits' "[N3] a QUALIFIED selector seeks no text: an unknown qualifier is never read as the bare name (qualendpointcheck (h))"

q='{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"find_referencing_symbols","arguments":{"path":"'"$DIR"'","symbol":"kKeyHijacked"}}}'
a="$( printf '%s\n%s\n' '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{}}' "$q" | "$BIN" --mcp 2>/dev/null )"
has "$a" 'text_hits' "[P-mcp] MCP find_referencing_symbols' not-found document carries the text evidence"
has "$a" '{\"file\":\"lib/reply.js\",\"line\":2,\"n\":3}' "[P-mcp] ... in MCP's own \"file\" / \"line\" keys, as every MCP row (BX2 step 1)"
hasnt "$a" '\"p\":\"lib/' "[N-mcp] ... never the CLI-JSON \"p\":\"F:L\""
a="$( rw . --callers=kKeyHijacked --json )"
has "$a" '{"p":"lib/reply.js:2","n":3}' "[C-json] the CLI --json dialect keeps \"p\":\"F:L\""

echo "[N] a name no file holds: the answer is unchanged"
a="$( body "$( rw . --callers=noSuchNameAnywhere )" )"
hasnt "$a" 'text_hits' "[N1] no text_hits= when no file holds the name"
has "$a" '/>' "[N2] the root stays self-closing"
a="$( rw . --callers=kKeyHijacked )"
if [ "$( rw . --callers=kKeyHijacked )" = "$a" ]; then ok "[C1] two runs byte-identical"; else no "[C1] two runs differ"; fi

# ── X2 INLINE-GUARD 3b NOTFOUND: a file path or a receiver spelling is recovered in the same call (src/selectorrecover.h) ────
# Arm classes: [P] RED on the parent build; [N] byte-identical to RIPWIRE_NOTFOUND_RECOVER=0 (and to BASE_BIN= when given).
# Every group counts what it checked and FAILS on zero.
echo "[R] a selector the index can resolve is answered, not refused"
R="$DIR/recover"; mkdir -p "$R/ts/src/utils" "$R/ts/src/app" "$R/go/terraform" "$R/go/cmd"
printf 'export function parseUrl(s: string): URL {\n  return new URL(s);\n}\n\nexport function joinPath(a: string, b: string): string {\n  return a + "/" + b;\n}\n\nfunction internalOnly(x: number): number {\n  return x + 1;\n}\n\nexport function useInternal(): number {\n  return internalOnly(1);\n}\n' >"$R/ts/src/utils/url.ts"
printf "import { parseUrl, joinPath } from '../utils/url';\n\nexport function start(base: string): string {\n  const u = parseUrl(base);\n  return joinPath(u.pathname, 'index.html');\n}\n" >"$R/ts/src/app/main.ts"
printf 'package terraform\n\ntype Context struct {\n\tname string\n}\n\nfunc (c *Context) Plan(opts string) string {\n\treturn c.name + opts\n}\n\nfunc (c *Context) Apply() string {\n\treturn c.Plan("apply")\n}\n\ntype Other struct{}\n\nfunc (o *Other) Plan() int { return 1 }\n' >"$R/go/terraform/context.go"
printf 'package main\n\nimport "example.com/x/terraform"\n\nfunc run(c *terraform.Context) string {\n\treturn c.Plan("x")\n}\n\nfunc main() {\n\tvar c terraform.Context\n\trun(&c)\n}\n' >"$R/go/cmd/main.go"
printf 'module example.com/x\n\ngo 1.21\n' >"$R/go/go.mod"
rr(){ d=$1; shift; ( cd "$R/$d" && "$BIN" . "$@" 2>/dev/null ); }
rre(){ d=$1; shift; ( cd "$R/$d" && "$BIN" . "$@" 2>&1 >/dev/null ); }
roff(){ d=$1; shift; ( cd "$R/$d" && RIPWIRE_NOTFOUND_RECOVER=0 "$BIN" . "$@" 2>/dev/null ); }
rbase(){ d=$1; shift; ( cd "$R/$d" && "$BASE" . "$@" 2>/dev/null ); }
BASE="${BASE_BIN:-}"
seen=0
# F1: --callers=PATH answers for the file's definitions another file calls
for sel in src/utils/url.ts utils/url.ts ./src/utils/url.ts; do
    a="$( rr ts --callers="$sel" )"; rc=$?; b="$( body "$a" )"; seen=$((seen + 1))
    if [ "$rc" -eq 0 ]; then ok "[P-F1] --callers=$sel exits 0"; else no "[P-F1] --callers=$sel exit $rc"; fi
    hasnt "$b" 'found="0"' "[P-F1] --callers=$sel is not a not-found page"
    has "$b" 'file="src/utils/url.ts"' "[P-F1] --callers=$sel names the file it answered for"
    has "$b" 'n="start"' "[P-F1] --callers=$sel lists the caller in the other file"
    hasnt "$b" 'p="src/utils/url.ts:9"' "[P-F1] --callers=$sel: internalOnly (called only inside the file) is not a group"
    has "$a" 'file=:' "[P-F1] --callers=$sel: the legend defines file="
done
a="$( rr ts --callers=parseUrl )"
hasnt "$a" 'file=:' "[N-F1] a symbol answer carries no file= clause (present-only legend)"
# F2: --defs=PATH lists the file's definitions, each spelled FILE:NAME
a="$( rr ts --defs=src/utils/url.ts )"; rc=$?; b="$( body "$a" )"; seen=$((seen + 1))
if [ "$rc" -eq 0 ]; then ok "[P-F2] --defs=PATH exits 0"; else no "[P-F2] --defs=PATH exit $rc"; fi
for n in parseUrl joinPath internalOnly useInternal; do has "$b" "q=\"src/utils/url.ts:$n\"" "[P-F2] --defs=PATH lists $n"; done
has "$b" 'file="src/utils/url.ts"' "[P-F2] --defs=PATH names the file"
# F3: a receiver spelling binds Plan on Context
for sel in '(*Context).Plan' 'terraform.(*Context).Plan' '(Context).Plan' 'Context.Plan()'; do
    a="$( rr go --callers="$sel" )"; rc=$?; b="$( body "$a" )"; e="$( rre go --callers="$sel" )"; seen=$((seen + 1))
    if [ "$rc" -eq 0 ]; then ok "[P-F3] --callers='$sel' exits 0"; else no "[P-F3] --callers='$sel' exit $rc"; fi
    has "$b" 'defs="1"' "[P-F3] --callers='$sel' binds one definition"
    has "$b" 'sc="Context" p="terraform/context.go:7"' "[P-F3] --callers='$sel' binds Plan on Context"
    has "$b" 'n="run"' "[P-F3] --callers='$sel' lists run"
    has "$e" "' as '" "[P-F3] --callers='$sel': stderr says how the spelling was read"
done
a="$( rr go --callers='Plan()' )"; b="$( body "$a" )"; seen=$((seen + 1))
has "$b" 'defs="2"' "[P-F3] --callers='Plan()' binds both Plan definitions (both groups, never one)"
a="$( rr go --defs='(*Context).Plan' )"; b="$( body "$a" )"; seen=$((seen + 1))
has "$b" 'p="terraform/context.go:7"' "[P-F3] --defs='(*Context).Plan' answers Context.Plan"
# F4/F5 + OFF: a name that exists nowhere, an unknown qualifier, a path outside the index, and every recovery under the kill switch
for c in "go --callers=Nope.Plan" "go --callers=(*Nope).Plan" "go --callers=Plann" "ts --callers=src/nothere.ts" "ts --defs=src/nothere.ts" \
         "ts --callers=src/utils/url.ts" "ts --defs=src/utils/url.ts" "go --callers=(*Context).Plan" "go --defs=(*Context).Plan"; do
    set -- $c; d=$1; shift
    on="$( rr "$d" "$@" )"; off="$( roff "$d" "$@" )"; seen=$((seen + 1))
    case "$*" in
        *Nope*|*Plann*|*nothere*) if [ "$on" = "$off" ]; then ok "[N] $*: unchanged (no recovery)"; else no "[N] $*: changed"; fi ;;
        *) has "$( body "$off" )" 'found="0"' "[N-OFF] RIPWIRE_NOTFOUND_RECOVER=0 $*: today's not-found page" ;;
    esac
    if [ -n "$BASE" ]; then
        if [ "$off" = "$( rbase "$d" "$@" )" ]; then ok "[N-OFF] $*: OFF == parent"; else no "[N-OFF] $*: OFF differs from parent"; fi
    fi
done
has "$( rr go --callers=Plann )" 'near="Plan"' "[N-F4] did-you-mean kept"
# P1: the MCP twins recover the same way (find_referencing_symbols / find_symbol share the CLI binder)
mcpr(){ printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
    '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"'"$2"'","arguments":{"path":"'"$R/$1"'","symbol":"'"$3"'"}}}' \
    | perl -e 'alarm 30; exec @ARGV' "$BIN" "$R/$1" --mcp --no-cache 2>/dev/null | tail -1; }
for t in "ts find_referencing_symbols src/utils/url.ts start" "go find_referencing_symbols (*Context).Plan run" "go find_symbol (*Context).Plan Plan"; do
    set -- $t; seen=$((seen + 1))
    m="$( mcpr "$1" "$2" "$3" )"
    if printf '%s' "$m" | grep -q '"result"' && printf '%s' "$m" | grep -qF "$4"; then ok "[P-P1] MCP $2 $3 answers ($4)"; else no "[P-P1] MCP $2 $3 did not recover"; printf '%s\n' "$m" | cut -c1-300; fi
done
if [ "$seen" -gt 0 ]; then ok "[R] $seen recovery cases checked"; else no "[R] no recovery case checked"; fi

if [ "$fail" -eq 0 ]; then echo "notfoundtextcheck: ALL PASS"; else echo "notfoundtextcheck: FAIL"; fi
exit "$fail"
