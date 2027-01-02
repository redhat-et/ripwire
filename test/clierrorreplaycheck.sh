#!/usr/bin/env bash
# clierrorreplaycheck.sh — CLI-ERRORS (L4 trace audit, 2026-11-29): every CLI call that FAILED in the 60 arm-B agent
# sessions, replayed verbatim. Each must now either succeed, or print a corrected command that then succeeds.
#
# The failures (tmp/orch-1129/l4-trace-audit, error turns only):
#   missing <dir>     3 sessions  `ripwire --callers=SYM …` from the repository root
#   --graph-query     6 commands  one dead-code session (hono-17): KEY:VALUE terms, 3-arg and(), unquoted file() regex,
#                                 file() with its set left out
#   --grep A|B        2 commands  two where-defined sessions (hono-03, textual-04): a literal scan read the bars as text,
#                                 answered hits=0 complete=1, and the agent re-ran its native Grep (tmp/orch-1129/grep-why)
#
# Arms:
#   (A) each missing-<dir> argv, run from inside a git work tree: exit and stdout equal `ripwire . ARGV`, stdout
#       non-empty (S5 DIR-DEFAULT #908 owns this behaviour and its edge cases: test/dirdefaultcheck.sh)
#   (B) the same argv outside any git work tree: the same, `ripwire . ARGV` run there
#   (C) bare `ripwire` (no flags) inside a git work tree still prints the usage block, exit 1
#   (D) each refused --graph-query: exit 1, exactly two stderr lines, the first naming the nearest valid form; that form
#       runs (exit 0, a <query> element); the dead-code ones select the SAME rows as the working query the session
#       ended with; the example on line 2 runs
#   (E) a query with no repair (an unknown operator) keeps the parser's own three-line message
#   (F) the cases the implicit root must NOT take, as replayed here: --listen, a $HOME cwd, an empty positional, a run
#       validateConfig refuses
#   (G) no suggestion that would itself be refused or mean something else: an unresolved name, a `::` name, prose, all(x), a
#       quoted "all" (a name, never the whole set); a
#       threshold keeps its comparator (=N is exactly N, an explicit >=0 is every symbol); a 10 000-deep expression is refused by
#       name, no crash
#   (H) each literal --grep alternation: the answer is its regex reading (hits > 0, literal_hits="0", no complete=, the
#       attribute defined in both legends); a bar the literal scan DOES match, and a pattern with no bar, answer as
#       before (complete="1", no literal_hits=). Red on a binary without the fallback. A literal scan that could not read an
#       indexed file keeps its literal answer and its unread_files= (its zero is no total).
# Premise: every arm counts what it replayed and FAILs on zero; (A)+(D)+(H) must replay all 11 trace commands.
#
#   bash test/clierrorreplaycheck.sh [BIN]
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" clierrorreplaycheck   # a binary that cannot run fails every arm: stop before them
echo "clierrorreplaycheck: BIN=$BIN"
unset RIPWIRE_DEV   # (F) expects the dev-gate refusal of --anchor
HOME="${HOME:-/nonexistent-home}"
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"

# ── the fixture: a small TS + Go repository with one function nothing calls (unusedHelper) ─────────────────────────
REPO="$TMP/repo"; mkdir -p "$REPO/src/utils" "$REPO/internal/terraform"
cat >"$REPO/src/utils/url.ts" <<'EOF'
export function splitPath(path: string): string[] {
  return path.split('/')
}
export function getPath(url: string): string {
  return splitPath(url).join('/')
}
export function unusedHelper(x: number): number {
  return x + 1
}
EOF
cat >"$REPO/src/compose.ts" <<'EOF'
import { getPath } from './utils/url'
export function compose(a: string): string {
  return getPath(a)
}
export function main(): string {
  return compose('x')
}
EOF
cat >"$REPO/src/http-exception.ts" <<'EOF'
export class HTTPException extends Error {
  status = 500
}
const a = 1
const b = 2
export const mask = a|b
EOF
cat >"$REPO/reactive.py" <<'EOF'
class reactive:
    pass


class var(reactive):
    pass
EOF
cat >"$REPO/internal/terraform/context.go" <<'EOF'
package terraform

type Context struct{}

func (c *Context) Plan() int { return 1 }

func Run() int {
	c := &Context{}
	return c.Plan()
}
EOF
( cd "$REPO" && git init -q && git add -A && git -c user.name=t -c user.email=t@example.invalid commit -qm fixture ) \
    || { echo "could not build the git fixture"; exit 2; }
PLAIN="$TMP/plain"; mkdir -p "$PLAIN"; ( cd "$REPO" && tar cf - --exclude=.git . ) | ( cd "$PLAIN" && tar xf - )
[ -d "$PLAIN/src/utils" ] && [ ! -e "$PLAIN/.git" ] || { echo "could not build the non-git copy"; exit 2; }
# the non-git copy must not sit inside a work tree either (mktemp lives outside this checkout; prove it)
( cd "$PLAIN" && git rev-parse --is-inside-work-tree >/dev/null 2>&1 ) && { echo "premise: $PLAIN is inside a git work tree"; exit 2; }

replayed=0

# ── (A)/(B) missing <dir> — the three trace argv, verbatim after `ripwire` ─────────────────────────────────────────
nodir_argv=(
    '--callers=src/utils/url.ts --legend=compact'          # 14-hono-20
    '--callers=compose --legend=compact'                   # 24-hono-06
    '--callers=terraform.Context.Plan --legend=compact'    # 58-ld-terraform-08
)
nodir_rc=( 0 0 0 )   # the explicit `ripwire . ARGV` exit. A file path was no --callers symbol (exit 1, that session's own next call)
                     # until INLINE-GUARD 3b (#977) answered it as file=: the callers of the file's definitions (train 0.7.1)
a_n=0; b_n=0
for k in "${!nodir_argv[@]}"; do
    line="${nodir_argv[$k]}"
    read -r -a args <<<"$line"
    replayed=$(( replayed + 1 ))
    ( cd "$REPO" && "$BIN" . "${args[@]}" >"$TMP/x.out" 2>"$TMP/x.err" ); xrc=$?
    [ "$xrc" = "${nodir_rc[$k]}" ] || no "(A) premise: ripwire . $line exited $xrc, expected ${nodir_rc[$k]}"
    ( cd "$REPO" && "$BIN" "${args[@]}" >"$TMP/i.out" 2>"$TMP/i.err" ); irc=$?
    if [ -s "$TMP/i.out" ] && [ "$irc" = "$xrc" ] && cmp -s "$TMP/i.out" "$TMP/x.out"; then
        a_n=$(( a_n + 1 )); ok "(A) git cwd: ripwire $line == ripwire . $line (exit $irc, $( wc -c <"$TMP/i.out" | tr -d ' ' ) B)"
    else
        no "(A) git cwd: ripwire $line: exit $irc vs $xrc, stdout $( wc -c <"$TMP/i.out" | tr -d ' ' ) vs $( wc -c <"$TMP/x.out" | tr -d ' ' ) B, stderr: $( head -c 200 "$TMP/i.err" )"
    fi
    ( cd "$PLAIN" && "$BIN" . "${args[@]}" >"$TMP/px.out" 2>/dev/null ); pxrc=$?
    ( cd "$PLAIN" && "$BIN" "${args[@]}" >"$TMP/p.out" 2>"$TMP/p.err" ); prc=$?
    if [ -s "$TMP/p.out" ] && [ "$prc" = "$pxrc" ] && cmp -s "$TMP/p.out" "$TMP/px.out"; then
        b_n=$(( b_n + 1 )); ok "(B) non-git cwd: ripwire $line == ripwire . $line there (exit $prc)"
    else
        no "(B) non-git cwd: ripwire $line: exit $prc vs $pxrc, stderr: $( head -c 300 "$TMP/p.err" )"
    fi
done
[ "$a_n" -gt 0 ] || no "(A) premise: zero missing-<dir> replays passed"
[ "$b_n" -gt 0 ] || no "(B) premise: zero non-git replays passed"

# ── (C) bare `ripwire` is still a first-run usage answer ───────────────────────────────────────────────────────────
( cd "$REPO" && "$BIN" >"$TMP/u.out" 2>"$TMP/u.err" </dev/null ); urc=$?
if [ "$urc" = 1 ] && [ ! -s "$TMP/u.out" ] && grep -qF 'no <dir> given' "$TMP/u.err" \
   && grep -qF 'ripwire --help=--for' "$TMP/u.err"; then
    ok "(C) bare ripwire in a git work tree: usage block, exit 1"
else
    no "(C) bare ripwire: exit $urc, stderr: $( head -c 200 "$TMP/u.err" )"
fi

# ── (D) refused --graph-query — the six trace expressions (root as the session gave it) ─────────────────────────────
WORKING='not(and(kind(all,fn),file(all,"src/utils")),fanin(all,1))'   # the form hono-17 finally ran (turn 10)
rows(){ grep -o '<s [^>]*/>' "$1" | sort; }
( cd "$REPO" && "$BIN" . --graph-query="$WORKING" --legend=compact >"$TMP/w.out" 2>/dev/null ) || no "(D) the session's working query does not run"
grep -q 'n="unusedHelper"' "$TMP/w.out" && ! grep -q 'n="getPath"' "$TMP/w.out" \
    && ok "(D) premise: the working query selects unusedHelper and not getPath" || no "(D) premise: working query rows: $( rows "$TMP/w.out" | tr '\n' ' ' )"
rows "$TMP/w.out" >"$TMP/w.rows"
gq_root=( src/utils . . . . . )
gq_expr=(
    'kind:fn fan-in:0'
    'and(fanin(all,0),kind(all,fn),file(all,"src/utils/"))'
    'and(fanin(all,0),kind(all,fn),file(all,src/utils))'
    'file(all,src/utils)'
    'and(fanin(all,0),kind(all,fn),file(all,"src/utils"))'
    'and(fanin(all,0),kind(all,fn),file("src/utils"))'
)
gq_same=( no yes yes no yes yes )   # the dead-code ones (fan-in 0 + file) must select what WORKING selects
d_n=0
for i in "${!gq_expr[@]}"; do
    r="${gq_root[$i]}"; e="${gq_expr[$i]}"
    replayed=$(( replayed + 1 ))
    ( cd "$REPO" && "$BIN" "$r" --graph-query="$e" --legend=compact >"$TMP/g.out" 2>"$TMP/g.err" ); grc=$?
    first="$( head -1 "$TMP/g.err" )"
    fix="$( printf '%s' "$first" | sed -n "s/.* — nearest valid form: --graph-query='\([^']*\)'.*/\1/p" )"   # repairs here hold no '
    case "$e" in
        *fanin\(all,0\)*|*fan-in:0*)
            printf '%s' "$first" | grep -qF '(fanin(S,0) read as: no callers)' || no "(D) '$e': line 1 does not say how fanin(S,0) was read";;
    esac
    if [ "$grc" != 1 ] || [ "$( wc -l <"$TMP/g.err" | tr -d ' ' )" != 2 ] || [ -z "$fix" ] || [ -s "$TMP/g.out" ]; then
        no "(D) $r --graph-query='$e': exit $grc, stderr: $( head -c 300 "$TMP/g.err" )"; continue
    fi
    ( cd "$REPO" && "$BIN" "$r" --graph-query="$fix" --legend=compact >"$TMP/f.out" 2>"$TMP/f.err" ); frc=$?
    if [ "$frc" != 0 ] || ! grep -q '<query ' "$TMP/f.out"; then
        no "(D) the nearest valid form '$fix' did not run (exit $frc): $( head -c 200 "$TMP/f.err" )"; continue
    fi
    if [ "${gq_same[$i]}" = yes ] && ! cmp -s <( rows "$TMP/f.out" ) "$TMP/w.rows"; then
        no "(D) '$fix' selects other rows than the session's working query: $( rows "$TMP/f.out" | tr '\n' ' ' )"; continue
    fi
    d_n=$(( d_n + 1 )); ok "(D) '$e' -> '$fix' runs ($( grep -o 'count="[0-9]*"' "$TMP/f.out" | head -1 ))"
done
[ "$d_n" -gt 0 ] || no "(D) premise: zero --graph-query replays passed"
example="$( sed -n "2s/.*e\.g\. --graph-query='\([^']*\)'.*/\1/p" "$TMP/g.err" )"
if [ -n "$example" ] && ( cd "$REPO" && "$BIN" . --graph-query="$example" >"$TMP/e.out" 2>/dev/null ) && grep -q 'n="unusedHelper"' "$TMP/e.out"; then
    ok "(D) the line-2 example '$example' runs and lists unusedHelper"
else
    no "(D) the line-2 example '$example' did not run"
fi

# ── (E) no repair: the parser's own message, unchanged ─────────────────────────────────────────────────────────────
( cd "$REPO" && "$BIN" . --graph-query='frob(all)' >/dev/null 2>"$TMP/n.err" ); nrc=$?
if [ "$nrc" = 1 ] && [ "$( head -1 "$TMP/n.err" )" = "ripwire: --graph-query: unknown operator 'frob'" ] && grep -q '^  grammar: ' "$TMP/n.err" \
   && ! grep -q 'nearest valid form' "$TMP/n.err"; then
    ok "(E) an unknown operator keeps the three-line parser message, no suggestion"
else
    no "(E) unknown operator: exit $nrc, stderr: $( head -c 300 "$TMP/n.err" )"
fi

# ── (F) where the implicit root must not apply ─────────────────────────────────────────────────────────────────────
f_n=0
fcase()   # NAME WANT-STDERR-SUBSTRING CWD HOME-VALUE ARGV…
{
    local name="$1" want="$2" cwd="$3" home="$4"; shift 4
    ( cd "$cwd" && HOME="$home" "$BIN" "$@" >"$TMP/fo" 2>"$TMP/fe" </dev/null ); local rc=$?
    if [ "$rc" != 0 ] && [ ! -s "$TMP/fo" ] && grep -qF -- "$want" "$TMP/fe"; then
        f_n=$(( f_n + 1 )); ok "(F) $name: refused (exit $rc), no implicit root"
    else
        no "(F) $name: exit $rc, stdout $( wc -c <"$TMP/fo" | tr -d ' ' ) B, stderr: $( head -c 300 "$TMP/fe" )"
    fi
}
fcase "--listen without a root"     'serves ONE workspace fixed at startup' "$REPO"      "$HOME" --listen=127.0.0.1:8765
fcase "cwd is \$HOME (a git repo)"  'is a home/system directory'           "$REPO"      "$REPO" --callers=compose
fcase "an empty positional"         'no <dir> given'            "$REPO"      "$HOME" "" --callers=compose
fcase "a run validateConfig refuses" '--anchor is experimental'            "$REPO"      "$HOME" --anchor
[ "$f_n" = 4 ] || no "(F) premise: $f_n of 4 cases passed"

# ── (G) a suggestion is never a refusal, a different meaning, or a crash ───────────────────────────────────────────
g_n=0
for e in 'callers(nosuchthing)' 'callers(path::join)' 'functions with no callers'; do
    ( cd "$REPO" && "$BIN" . --graph-query="$e" >/dev/null 2>"$TMP/ge" ); grc=$?
    if [ "$grc" = 1 ] && ! grep -qF 'nearest valid form' "$TMP/ge" && grep -q '^  grammar: ' "$TMP/ge"; then
        g_n=$(( g_n + 1 )); ok "(G) '$e': no suggestion, the parser's own message"
    else
        no "(G) '$e': exit $grc, stderr: $( head -c 300 "$TMP/ge" )"
    fi
done
# (G) a threshold keeps its comparator: =N / ==N is exactly N (at least N less at least N+1; the strict filters keep >= N), an
#     explicit >=0 keeps every symbol (only a bare or equal 0 reads as "no callers"), and all(x) has no strict form
#     A QUOTED "all" is a name, never the whole set (CodeRabbit #973): no symbol here is named all, so callers("all") and
#     callers('all') get no suggestion (name("all") does not resolve) where the quotes used to fall away into callers(all);
#     a bare top-level all still reads as the whole set. Nor is fanin("all",0) hoisted into the every-symbol not() (CodeRabbit #984).
gt_expr=( 'cx:==2'                    'cx:=2'                    'fanin:==3'                       'fanin:>=0'      'fanin:==0'             'cx:>2'      'all(name("nosuchthing"))' 'and(fanin(all(name("nosuchthing")),0),kind(all,fn))'
          'callers("all")' "callers('all')" 'and(fanin("all",0),kind(fn))' 'all kind:fn' 'ccx:>14' 'cognitive:==2' )
gt_want=( 'not(cx(all,2),cx(all,3))' 'not(cx(all,2),cx(all,3))' 'not(fanin(all,3),fanin(all,4))' 'fanin(all,0)'   'not(all,fanin(all,1))' 'cx(all,3)'  ''                         ''
          ''               ''               ''                             'and(all,kind(all,fn))' 'ccx(all,15)' 'not(ccx(all,2),ccx(all,3))' )
gt_n=0
for i in "${!gt_expr[@]}"; do
    e="${gt_expr[$i]}"; want="${gt_want[$i]}"
    ( cd "$REPO" && "$BIN" . --graph-query="$e" >/dev/null 2>"$TMP/gt" ); gtrc=$?
    got="$( head -1 "$TMP/gt" | sed -n "s/.* — nearest valid form: --graph-query='\([^']*\)'.*/\1/p" )"
    if [ "$gtrc" = 1 ] && [ "$got" = "$want" ] && { [ -n "$want" ] || grep -q '^  grammar: ' "$TMP/gt"; }; then
        gt_n=$(( gt_n + 1 )); ok "(G) '$e' -> ${want:-no suggestion, the parser message}"
    else
        no "(G) '$e': exit $gtrc, suggested '$got', want '${want:-none}'"
    fi
done
[ "$gt_n" = "${#gt_expr[@]}" ] || no "(G) premise: $gt_n of ${#gt_expr[@]} comparator cases passed"
deep="$( python3 -c 'print("cx(" * 10000 + "all" + ",1)" * 10000)' )"
( cd "$REPO" && ulimit -s 2048 && "$BIN" . --graph-query="$deep" >/dev/null 2>"$TMP/gd" ); drc=$?
if [ "$drc" = 1 ] && grep -qF 'nests deeper than' "$TMP/gd"; then
    g_n=$(( g_n + 1 )); ok "(G) a 10 000-deep expression is refused by name (exit 1), no crash"
else
    no "(G) deep expression: exit $drc, stderr: $( head -c 200 "$TMP/gd" )"
fi
[ "$g_n" = 4 ] || no "(G) premise: $g_n of 4 cases passed"

# ── (H) a literal --grep alternation that matched nothing answers with its regex reading ────────────────────────────
grep_alt=(
    'class HTTPException|HTTPException =|function HTTPException'   # 13-hono-03
    '^(class reactive|class var|^reactive|^var)'                   # 05-textual-04
)
h_n=0
for e in "${grep_alt[@]}"; do
    replayed=$(( replayed + 1 ))
    ( cd "$REPO" && "$BIN" . --grep="$e" --legend=compact >"$TMP/h.out" 2>"$TMP/h.err" ); hrc=$?
    root="$( grep -o '<grep [^>]*' "$TMP/h.out" )"
    hits="$( printf '%s' "$root" | sed -n 's/.* hits="\([0-9]*\)".*/\1/p' )"
    if [ "$hrc" = 0 ] && [ "${hits:-0}" -gt 0 ] && printf '%s' "$root" | grep -qF ' literal_hits="0"' && ! printf '%s' "$root" | grep -qF ' complete="1"' \
       && grep -qF 'literal_hits=0:' "$TMP/h.out"; then
        h_n=$(( h_n + 1 )); ok "(H) --grep='$e': regex reading, hits=$hits, literal_hits=\"0\", no complete=, defined in the compact legend"
    else
        no "(H) --grep='$e': exit $hrc, root: $( printf '%s' "$root" | head -c 300 )"
    fi
done
( cd "$REPO" && "$BIN" . --grep='class HTTPException|HTTPException =|function HTTPException' --legend=full >"$TMP/hf.out" 2>/dev/null )   # status: the answer root is the verdict; a refusal leaves none and arm H FAILs
( cd "$REPO" && "$BIN" . --grep='class HTTPException|HTTPException =|function HTTPException' >"$TMP/hd.out" 2>/dev/null )   # status: the answer root is the verdict; a refusal leaves none and arm H FAILs
if grep -qF 'literal_hits= (present only' "$TMP/hf.out" && grep -qF 'literal_hits=0:' "$TMP/hd.out"; then
    h_n=$(( h_n + 1 )); ok "(H) the full and the default legends define literal_hits="
else
    no "(H) literal_hits= undefined in the full ($( grep -c 'literal_hits= (present' "$TMP/hf.out" )) or default ($( grep -c 'literal_hits=0:' "$TMP/hd.out" )) legend"
fi
# controls: a bar the literal scan matches, and a pattern without one, answer as before
for e in 'a|b' 'class HTTPException'; do
    ( cd "$REPO" && "$BIN" . --grep="$e" --legend=compact >"$TMP/hc.out" 2>/dev/null ); crc=$?
    root="$( grep -o '<grep [^>]*' "$TMP/hc.out" )"
    if [ "$crc" = 0 ] && printf '%s' "$root" | grep -qF ' complete="1"' && ! printf '%s' "$root" | grep -qF 'literal_hits'; then
        h_n=$(( h_n + 1 )); ok "(H) control --grep='$e': literal answer, complete=\"1\", no literal_hits="
    else
        no "(H) control --grep='$e': exit $crc, root: $( printf '%s' "$root" | head -c 300 )"
    fi
done
[ "$h_n" = 5 ] || no "(H) premise: $h_n of 5 cases passed"
# (H) a literal zero is a TOTAL only when the literal scan read every indexed file: indexed warm, then one file made unreadable,
#     the zero-hit alternation keeps the literal answer and its unread_files= disclosure (no regex reading, no literal_hits=)
UH="$TMP/unreadalt"; mkdir -p "$UH/tree" "$UH/xdg"
printf 'export class zqAltTok {}\n' >"$UH/tree/a.ts"
printf 'export const zqOtherTok = 1\n' >"$UH/tree/b.ts"
XDG_CACHE_HOME="$UH/xdg" "$BIN" "$UH/tree" --grep='class zqAltTok|zqAltTok =' --legend=compact >"$UH/warm.out" 2>/dev/null   # status: the root it prints is the verdict; no literal_hits="0" there FAILs the premise below
if grep -o '<grep [^>]*' "$UH/warm.out" | grep -qF ' literal_hits="0"'; then
    chmod 000 "$UH/tree/b.ts"
    if cat "$UH/tree/b.ts" >/dev/null 2>&1; then
        printf '  SKIP  (H) unreadable: chmod 000 does not stop this user reading the file (root?)\n'
    else
        XDG_CACHE_HOME="$UH/xdg" "$BIN" "$UH/tree" --grep='class zqAltTok|zqAltTok =' --legend=compact >"$UH/cold.out" 2>/dev/null; uhrc=$?
        uroot="$( grep -o '<grep [^>]*' "$UH/cold.out" )"
        if [ "$uhrc" = 0 ] && printf '%s' "$uroot" | grep -qF ' unread_files="1"' && ! printf '%s' "$uroot" | grep -qF 'literal_hits' \
           && printf '%s' "$uroot" | grep -qF ' hits="0"'; then
            ok "(H) unreadable indexed file: the zero-hit alternation keeps its literal answer (hits=\"0\", unread_files=\"1\", no literal_hits=)"
        else
            no "(H) unreadable indexed file: exit $uhrc, root: $( printf '%s' "$uroot" | head -c 300 )"
        fi
    fi
    chmod 644 "$UH/tree/b.ts" 2>/dev/null
else
    no "(H) unreadable premise: with every file readable the alternation does not take its regex reading: $( grep -o '<grep [^>]*' "$UH/warm.out" | head -c 300 )"
fi

# (H) the regex reading is a regex answer in full: an engine that gives up on a file REFUSES it, as every --regex does — exit 1,
#     the file named on stderr, no answer on stdout (no literal_hits="0" root). Reachable only through the fault switch, which
#     NDEBUG compiles out (the probe below is regexguardcheck's).
RIPWIRE_FAULT_CHARGE_BUFFER=1 "$BIN" "$REPO" --top-k=5 --pack-signatures --no-cache >/dev/null 2>"$TMP/hx_probe.err"   # status: a probe; its stderr decides whether fault switches are compiled in
if grep -aq 'open_memstream failed' "$TMP/hx_probe.err"; then
    ( cd "$REPO" && RIPWIRE_FAULT_REGEX_MATCH=1 "$BIN" . --grep='class HTTPException|HTTPException =|function HTTPException' --no-cache >"$TMP/hx.out" 2>"$TMP/hx.err" ); hxrc=$?
    if [ "$hxrc" = 1 ] && [ ! -s "$TMP/hx.out" ] && grep -aqE 'refused, no hit is reported: .* first src/' "$TMP/hx.err"; then
        ok "(H) an abandoned regex reading refuses (exit 1, the file named on stderr, no answer)"
    else
        no "(H) abandoned regex reading: exit $hxrc, stdout $( wc -c <"$TMP/hx.out" | tr -d ' ' ) B, stderr: $( grep -av '^\[' "$TMP/hx.err" | head -c 300 )"
    fi
else
    printf '  INFO  (H) abandoned regex reading: fault switches are compiled out (NDEBUG); the refusal is regexguardcheck'"'"'s contract\n'
fi

echo "replayed=$replayed (want 11: 3 missing <dir> + 6 --graph-query + 2 --grep alternations)"
[ "$replayed" = 11 ] || no "premise: replayed $replayed trace commands, not 11"
[ "$fail" = 0 ] && echo "clierrorreplaycheck: PASS" || echo "clierrorreplaycheck: FAIL"
exit "$fail"
