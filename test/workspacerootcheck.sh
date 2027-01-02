#!/usr/bin/env bash
# workspacerootcheck.sh — the gate for per-member containment of `paths[]` workspace KEYS on the stdio edit pin.
#
# THE DEFECT. A `paths:[a, b]` request does not put a path in `path`; it puts the synthetic workspace
# KEY — the members' real paths joined by '\x1f' with a trailing separator (`mcpWorkspaceKey`, in
# src/mcpindex.h). That key is NOT a filesystem path, but the stdio edit-verb pin judged it with
# `mcpPathInsideRoot` (src/mcp.h), a string prefix test. So the FIRST-SORTED member decided for every
# member: with `[R/a, RR/z]` the key begins with R/a, the prefix matched, the whole request was ADMITTED
# — and the edit silently rewrote RR/z/victim.c, a tree entirely outside the pinned workspace. No
# refusal, no disclosure. The member that decides is the one whose LABEL sorts first (the label sort in
# src/workspace.h), and `label` is the shortest unique whole-segment SUFFIX of the real path, not the path
# itself — so argv order cannot move it (that is the determinism rule, applied to a security decision).
#
# THE FIX. Containment is decided per MEMBER at both key-blind gates; a violation refuses -32602 and
# NAMES the offending member. A single-root non-key path is untouched — it keeps the shipped sentence
# byte for byte (mcprobustcheck D-2 pins that string).
#
# ARMS (all on EDIT verbs — read verbs keep "a request may name any path" on every tier):
#   W1  stdio ESCAPE [R/a, RR/z]: refused, names RR/z, victim BYTE-IDENTICAL.   RED at base (served+written)
#   W2  argv-swap [RR/z, R/a]: SAME verdict AND the same named member as W1.   RED at base x2 — both
#       orders SERVE the escape (the label sort canonicalizes argv, so one key is built from either
#       order and the shared verdict is the defect); both refuse naming RR/z post-fix. Invariance is
#       the POST-fix property, not a base one.
#   W3  reason-fix [R/a, T/O1] (outside member's label sorts FIRST): refused at base AND post-fix, but
#       post-fix it names T/O1 — the refusal must survive the sort variable moving, not depend on it.
#   W4  all-inside control [R/a, R/b]: SERVED and the edit lands.              GREEN both sides — the fix
#       must not over-block what already worked (multirootcheck's A11 arm owns it in full).
#   W5  plain outside path (non-key): refused with the SHIPPED sentence, no member clause. Byte-exact.
#   W6  multi-root-started stdio: `ripwire R/a R/b --mcp` makes defaultRoot ITSELF the key
#       (mcpStdioPolicy). Its OWN key must still edit — a member-vs-key containment test would refuse
#       everything and turn a working start into an outage.        GREEN both sides (this is the trap)
#   W7  HTTP: a `paths` request is refused with the one-workspace sentence, not the "run a second
#       server for the other tree" misdirection; a PLAIN path keeps the shipped sentence.
#
# WHY W7 ASSERTS THE REFUSAL RATHER THAN ADMISSION. An all-inside workspace could be ADMITTED over HTTP.
# It is refused on purpose: one listener is pinned to ONE workspace (mcpserver.h §2b), --listen advertises
# a single root, and the catalog's root properties (pinnedRootHasGit / pinnedRootIsGitDir) are resolved
# ONCE and fixed for the listener's life — admitting a different workspace per request would let
# tools/list describe a tree the call is not executing against. What was wrong there was the SENTENCE.
#
#   W8  multi-root-started stdio, SUBSET of the startup roots: `ripwire R/a R/b RR/z --mcp` then
#       `paths:[R/a,R/b]`. No member is outside, so mcpOutOfWorkspaceMember reports none, but the request's
#       key is not the startup key, so the whole-path test refuses it with the shipped sentence and the file
#       is untouched. That refusal is INTENTIONAL and fails closed: a server started on a workspace serves
#       that workspace, and a smaller root set is a different one. The arm pins it so that admitting subsets
#       later is a deliberate, reviewed change and not a side effect. Beside it: a subset naming a member
#       OUTSIDE the startup roots is refused naming it, the FULL startup workspace is still served, and a
#       PLAIN outside path keeps the shipped sentence.
#
# Suite mechanics: `bash test/workspacerootcheck.sh [BIN]`; RIPWIRE_BIN honoured; BOTH seams (the
# multirootcheck trap #20: a relative path must be resolved against $ROOT, or a red-first run silently
# measures the wrong binary). No git fixture is built here, so test/lib/clean-env.sh has nothing to
# clean — this gate only writes plain files into a scratch tree.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"

fail=0
# ARITHMETIC attribute, not a bare assignment: `rows+=1` on a plain variable STRING-APPENDS, so the
# counter reads 0, 01, 011, ... and the declared-row guard compares that against 14 and fails a gate
# that emitted every row. (Measured: the guard reported "emitted 011111111111111".) With `declare -i`
# the same `+=` is numeric, and it still avoids gateexitcheck's BUMP regex — see the note below.
declare -i rows=0
# Every arm calls ok/no; counting them here means an arm that SKIPS ITSELF (an early return, a
# `case` with no matching branch, a helper that produced empty output) cannot be mistaken for a pass.
# The gate ends by asserting it emitted the number of decision rows it declares — the "uniform zeros
# from a mis-shaped command" trap, closed at the source rather than by reading the output carefully.
#
# `rows+=1`, not `rows=$(( rows + 1 ))`, and the distinction is load-bearing: gateexitcheck's
# classifier takes a gate's failure accumulator to be the FIRST variable a FAIL-printing helper bumps
# (recorder_var -> BUMP, which matches `X=1` and `X=$(( X + 1 ))`). With the `$(( ))` spelling it read
# `rows` as the accumulator, ran this gate's terminal region with `rows=0`, and could not tell the
# declared-row guard below from a broken exit -- arm (B) failed with "not runnable in isolation".
# `+=` is not that regex's business, so the classifier now sees `fail` (the real accumulator, set in
# both helpers and read by the terminal `exit $fail`) and the row counter stays a plain counter.
ok(){ rows+=1; printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ fail=1; rows+=1; printf '  FAIL  %s\n' "$*"; }
EXPECTED_ROWS=20   # 7 arms x 2 decision rows (W1 W2 W3 W4 W5 W6 W7) + W8's 6

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" workspacerootcheck   # a binary that cannot run fails every arm: stop before them

# canonical spelling: the server names canonical paths, and a symlinked TMPDIR (GNU mktemp keeps its spelling) would not match
TMP="$( cd "$( mktemp -d )" && pwd -P )" || exit 2
trap 'rm -rf "$TMP"' EXIT

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize"}'

# The fixture. Labels are single segments on purpose so the sort variable is visible and controllable:
# a < b < z, and O1 < a (a capital sorts before lowercase in byte order) — so [R/a, T/O1] puts the
# OUTSIDE member first and [R/a, RR/z] puts the INSIDE member first. Same fixture, opposite decision.
mkfixture()
{
    rm -rf "$TMP/R" "$TMP/RR" "$TMP/T"
    mkdir -p "$TMP/R/a" "$TMP/R/b" "$TMP/RR/z" "$TMP/T/O1"
    printf 'int uniq_a( void ) { return 1; }\n' > "$TMP/R/a/va.c"
    printf 'int uniq_b( void ) { return 2; }\n' > "$TMP/R/b/vb.c"
    printf 'int uniq_z( void ) { return 3; }\n' > "$TMP/RR/z/vz.c"
    printf 'int uniq_o( void ) { return 4; }\n' > "$TMP/T/O1/vo.c"
}

# edit <root-to-start-on...> -- <paths-json> <file> <symbol>
# Prints the last stdout line (the JSON-RPC response).
edit()
{
    local startargs=()
    while [ "$1" != "--" ]; do startargs+=("$1"); shift; done
    shift
    printf '%s\n' "$INIT" \
      "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"replace_symbol_body\",\"arguments\":{\"paths\":$1,\"file\":\"$2\",\"symbol\":\"$3\",\"new_body\":\"int $3( void ) { return 999; }\"}}}" \
      | ( cd "$TMP" && "$BIN" "${startargs[@]}" --mcp 2>/dev/null | tail -1 )
}
editpath()   # editpath <startroot> -- <path> <file> <symbol>
{
    local startargs=()
    while [ "$1" != "--" ]; do startargs+=("$1"); shift; done
    shift
    printf '%s\n' "$INIT" \
      "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"replace_symbol_body\",\"arguments\":{\"path\":$1,\"file\":\"$2\",\"symbol\":\"$3\",\"new_body\":\"int $3( void ) { return 999; }\"}}}" \
      | ( cd "$TMP" && "$BIN" "${startargs[@]}" --mcp 2>/dev/null | tail -1 )
}
sha(){ shasum -a 256 "$1" 2>/dev/null | awk '{print $1}'; }

echo "=== W1/W2 — the stdio escape, and argv-swap invariance ==="
mkfixture
before="$( sha "$TMP/RR/z/vz.c" )"
# R/a sorts before RR/z ('a' < 'z'), so the in-root member heads the key: the base binary ADMITS this.
r1="$( edit "$TMP/R" -- "[\"$TMP/R/a\",\"$TMP/RR/z\"]" vz.c uniq_z )"
after="$( sha "$TMP/RR/z/vz.c" )"
case "$r1" in
    *'-32602'*"$TMP/RR/z"*|*'-32602'*"/private${TMP}/RR/z"*)
        ok "(W1) escape [R/a,RR/z]: REFUSED -32602 naming the offending member RR/z" ;;
    *'-32602'*)
        no "(W1) escape refused but did NOT name RR/z — a caller cannot tell which member escaped: $( printf '%s' "$r1" | head -c 220 )" ;;
    *'"result"'*)
        no "(W1) escape ADMITTED — the outside member's file was fair game: $( printf '%s' "$r1" | head -c 200 )" ;;
    *)  no "(W1) unexpected: $( printf '%s' "$r1" | head -c 200 )" ;;
esac
[ "$before" = "$after" ] \
    && ok "(W1) the refused escape left RR/z/vz.c BYTE-IDENTICAL (a refusal that still wrote is not a refusal)" \
    || no "(W1) RR/z/vz.c CHANGED under a refusal — the escape still landed"

mkfixture
r2="$( edit "$TMP/R" -- "[\"$TMP/RR/z\",\"$TMP/R/a\"]" vz.c uniq_z )"
v1=refused; case "$r1" in *'"result"'*) v1=served;; esac
v2=refused; case "$r2" in *'"result"'*) v2=served;; esac
if [ "$v1" = "$v2" ] && [ "$v1" = refused ]; then
    ok "(W2) argv-swap [RR/z,R/a] gives the SAME verdict (refused) — argv order cannot decide admission"
else
    no "(W2) argv-swap must give the SAME REFUSED verdict: [$TMP/R/a,RR/z] → $v1, [$TMP/RR/z,R/a] → $v2 (the label sort must build the key, never decide the answer)"
fi
case "$r2" in
    *"-32602"*"RR/z"*|*"-32602"*"/private${TMP}/RR/z"*) ok "(W2) argv-swap names the SAME member (RR/z) — the refusal is by containment, not by order" ;;
    *) no "(W2) argv-swap names a different member or none: $( printf '%s' "$r2" | head -c 220 )" ;;
esac

echo
echo "=== W3 — reason-fix: the same verdict for a reason that survives the sort moving ==="
mkfixture
# 'O1' < 'a' in byte order, so here the OUTSIDE member heads the key: the base binary refuses this one
# by ACCIDENT of the sort. Post-fix it must still refuse — and name O1.
before="$( sha "$TMP/T/O1/vo.c" )"
r3="$( edit "$TMP/R" -- "[\"$TMP/R/a\",\"$TMP/T/O1\"]" vo.c uniq_o )"
after="$( sha "$TMP/T/O1/vo.c" )"
case "$r3" in
    *'-32602'*)
        case "$r3" in
            *"T/O1"*) ok "(W3) reason-fix [R/a,T/O1]: still REFUSED, and it names O1 — the verdict no longer rides on the sort" ;;
            *)        no "(W3) reason-fix refused but does not name O1: $( printf '%s' "$r3" | head -c 220 )" ;;
        esac ;;
    *'"result"'*) no "(W3) reason-fix ADMITTED — a member entirely outside the pinned root: $( printf '%s' "$r3" | head -c 200 )" ;;
    *) no "(W3) unexpected: $( printf '%s' "$r3" | head -c 200 )" ;;
esac
# NOTE: an earlier version of this row read `[ "$( sha f )" = "$( sha f )" ]` — a file compared with
# ITSELF, true unconditionally. It was caught by asking which green rows at base could be green for no
# reason at all (the A4 class), and it is recorded rather than quietly fixed: a gate arm that cannot
# fail is worse than a missing arm, because it reads as coverage.
[ "$before" = "$after" ] \
    && ok "(W3) T/O1/vo.c left byte-identical by the refusal (hash captured BEFORE the request, not after)" \
    || no "(W3) T/O1/vo.c CHANGED under the reason-fix refusal"

echo
echo "=== W4 — all-inside control: the fix must not over-block ==="
mkfixture
before="$( sha "$TMP/R/a/va.c" )"
r4="$( edit "$TMP/R" -- "[\"$TMP/R/a\",\"$TMP/R/b\"]" va.c uniq_a )"
after="$( sha "$TMP/R/a/va.c" )"
case "$r4" in
    *'"result"'*) ok "(W4) all-inside [R/a,R/b]: SERVED — a workspace every member of which is inside still works" ;;
    *) no "(W4) all-inside workspace REFUSED — the fix over-blocks A11's own capability: $( printf '%s' "$r4" | head -c 220 )" ;;
esac
[ "$before" != "$after" ] \
    && ok "(W4) the all-inside edit actually LANDED on disk (served means written, not just reported)" \
    || no "(W4) all-inside reported success but R/a/va.c is byte-identical"

echo
echo "=== W5 — a plain outside path keeps the SHIPPED sentence, byte for byte ==="
mkfixture
r5="$( editpath "$TMP/R" -- "\"$TMP/RR/z\"" vz.c uniq_z )"
shipped='path outside workspace; start the server on that root or pass an absolute in-root path'
# EXACT, not substring: `*"$shipped"*` would also pass a message that appended a clause to it, which is
# precisely the regression this row exists to catch. Extract the message and compare the whole string.
m5="$( printf '%s' "$r5" | sed -n 's/.*"message":"\([^"]*\)".*/\1/p' )"
if [ "$m5" = "$shipped" ]; then
    ok "(W5) plain outside path: the message is EXACTLY the shipped sentence (no clause appended)"
elif [ -z "$m5" ]; then
    no "(W5) no refusal message at all for a plain outside path: $( printf '%s' "$r5" | head -c 220 )"
else
    no "(W5) plain outside path's message is not the shipped sentence — got: $( printf '%s' "$m5" | head -c 240 )"
fi
case "$m5" in
    *'this `paths` request includes'*)
        no "(W5) a PLAIN path got the member-naming clause — the clause must be key-only" ;;
    *) ok "(W5) plain path carries no member clause (the key-only branch did not leak into the single-path case)" ;;
esac

echo
echo "=== W6 — multi-root-started stdio: defaultRoot is ITSELF a key; its own workspace must still work ==="
mkfixture
before="$( sha "$TMP/R/a/va.c" )"
r6="$( edit "$TMP/R/a" "$TMP/R/b" -- "[\"$TMP/R/a\",\"$TMP/R/b\"]" va.c uniq_a )"
after="$( sha "$TMP/R/a/va.c" )"
case "$r6" in
    *'"result"'*) ok "(W6) a server started on [R/a,R/b] still edits ITS OWN workspace key (no outage)" ;;
    *) no "(W6) a multi-root-started server now REFUSES its own key — per-member containment was compared against a KEY: $( printf '%s' "$r6" | head -c 240 )" ;;
esac
[ "$before" != "$after" ] \
    && ok "(W6) its own-key edit landed on disk" \
    || no "(W6) its own-key edit reported success but wrote nothing"

echo
echo "=== W7 — HTTP: a \`paths\` request gets the true condition; a plain path keeps the shipped one ==="
if command -v curl >/dev/null 2>&1; then
    mkfixture
    PORT=$(( 20000 + RANDOM % 20000 ))
    TOK="wkc-gate-$$"
    ACC='Accept: application/json, text/event-stream'
    "$BIN" "$TMP/R" --listen=127.0.0.1:"$PORT" --allow-remote-edits --mcp-token="$TOK" \
        >"$TMP/srv.out" 2>"$TMP/srv.err" &
    SRV=$!
    ready=0
    for _ in $( seq 1 60 ); do
        command curl -s -m 2 -o /dev/null -H "$ACC" -H 'Content-Type: application/json' \
            -H "Authorization: Bearer $TOK" -d "$INIT" "http://127.0.0.1:$PORT/mcp" 2>/dev/null && { ready=1; break; }
        kill -0 "$SRV" 2>/dev/null || break
        sleep 0.2
    done
    if [ "$ready" != 1 ]; then
        no "(W7) the HTTP listener never answered — $( head -c 160 "$TMP/srv.err" 2>/dev/null | tr '\n' ' ' )"
    else
        hq(){ command curl -s -m 10 -H "$ACC" -H 'Content-Type: application/json' \
                     -H "Authorization: Bearer $TOK" -d "$1" "http://127.0.0.1:$PORT/mcp" 2>/dev/null; }
        hr="$( hq "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"replace_symbol_body\",\"arguments\":{\"paths\":[\"$TMP/R/a\",\"$TMP/R/b\"],\"file\":\"va.c\",\"symbol\":\"uniq_a\",\"new_body\":\"int uniq_a( void ) { return 999; }\"}}}" )"
        case "$hr" in
            *'-32602'*'a `paths` workspace is not that workspace'*)
                ok "(W7) HTTP key refusal states the one-workspace condition (not 'run a second server for the other tree')" ;;
            *'-32602'*'second server for the other tree'*)
                no "(W7) HTTP key refusal still misdirects to a second server although every member is under this one: $( printf '%s' "$hr" | head -c 240 )" ;;
            *'-32602'*) no "(W7) HTTP key refusal changed to unrecognised wording: $( printf '%s' "$hr" | head -c 240 )" ;;
            *'"result"'*)
                no "(W7) HTTP admitted a \`paths\` workspace — §2b pins one listener to ONE workspace and the catalog's root properties are fixed for its life: $( printf '%s' "$hr" | head -c 200 )" ;;
            *) no "(W7) unexpected HTTP reply: $( printf '%s' "$hr" | head -c 200 )" ;;
        esac
        hp="$( hq "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"replace_symbol_body\",\"arguments\":{\"path\":\"$TMP/R/a\",\"file\":\"va.c\",\"symbol\":\"uniq_a\",\"new_body\":\"int uniq_a( void ) { return 999; }\"}}}" )"
        case "$hp" in
            *'second server for the other tree'*)
                ok "(W7) a PLAIN outside path keeps the shipped HTTP sentence (the key branch did not leak)" ;;
            *'a `paths` workspace is not that workspace'*)
                no "(W7) a plain path got the \`paths\` clause — the branch leaked: $( printf '%s' "$hp" | head -c 240 )" ;;
            *) no "(W7) plain-path HTTP refusal changed: $( printf '%s' "$hp" | head -c 240 )" ;;
        esac
    fi
    kill "$SRV" 2>/dev/null
    wait "$SRV" 2>/dev/null
else
    echo "  SKIP  (W7) curl is not available — the HTTP arms need it (present on macOS and CI Linux)"
fi

echo
echo "=== W8 — multi-root-started stdio: a SUBSET of the startup roots is REFUSED (fail closed, on purpose) ==="
# Started on THREE roots (R/a, R/b, RR/z); the request names two of them. The server is pinned to the workspace it was
# started on, and a subset is a different workspace (a different key). No member is outside, so this is the shipped
# plain sentence, not the member-naming one.
mkfixture
before="$( sha "$TMP/R/a/va.c" )"
r8="$( edit "$TMP/R/a" "$TMP/R/b" "$TMP/RR/z" -- "[\"$TMP/R/a\",\"$TMP/R/b\"]" va.c uniq_a )"
after="$( sha "$TMP/R/a/va.c" )"
m8="$( printf '%s' "$r8" | sed -n 's/.*"message":"\([^"]*\)".*/\1/p' )"
case "$r8" in
    *'-32602'*)
        if [ "$m8" = "$shipped" ]; then
            ok "(W8) subset [R/a,R/b] of a server started on [R/a,R/b,RR/z]: REFUSED -32602 with the shipped sentence"
        else
            no "(W8) subset refused but not with the shipped sentence — got: $( printf '%s' "${m8:-$r8}" | head -c 240 )"
        fi ;;
    *'"result"'*) no "(W8) subset of the startup roots was ADMITTED — the pin is no longer the workspace the server started on: $( printf '%s' "$r8" | head -c 220 )" ;;
    *)            no "(W8) subset: unexpected reply: $( printf '%s' "$r8" | head -c 220 )" ;;
esac
[ "$before" = "$after" ] \
    && ok "(W8) the refused subset left R/a/va.c BYTE-IDENTICAL" \
    || no "(W8) R/a/va.c CHANGED under the subset refusal"

mkfixture
before="$( sha "$TMP/T/O1/vo.c" )"
r8o="$( edit "$TMP/R/a" "$TMP/R/b" "$TMP/RR/z" -- "[\"$TMP/R/a\",\"$TMP/T/O1\"]" vo.c uniq_o )"
after="$( sha "$TMP/T/O1/vo.c" )"
case "$r8o" in
    *'-32602'*"T/O1"*) ok "(W8) a subset naming a member OUTSIDE the startup roots is still REFUSED, naming T/O1" ;;
    *'"result"'*)      no "(W8) a member outside the startup roots was ADMITTED: $( printf '%s' "$r8o" | head -c 220 )" ;;
    *)                 no "(W8) outside-member refusal changed or does not name T/O1: $( printf '%s' "$r8o" | head -c 220 )" ;;
esac
[ "$before" = "$after" ] \
    && ok "(W8) the refused outside-member subset left T/O1/vo.c BYTE-IDENTICAL" \
    || no "(W8) T/O1/vo.c CHANGED under the outside-member refusal"

mkfixture
r8f="$( edit "$TMP/R/a" "$TMP/R/b" "$TMP/RR/z" -- "[\"$TMP/R/a\",\"$TMP/R/b\",\"$TMP/RR/z\"]" va.c uniq_a )"
case "$r8f" in
    *'"result"'*) ok "(W8) the FULL startup workspace [R/a,R/b,RR/z] is still SERVED" ;;
    *)            no "(W8) the full startup workspace no longer edits: $( printf '%s' "$r8f" | head -c 220 )" ;;
esac

mkfixture
r8p="$( editpath "$TMP/R/a" "$TMP/R/b" "$TMP/RR/z" -- "\"$TMP/T/O1\"" vo.c uniq_o )"
m8p="$( printf '%s' "$r8p" | sed -n 's/.*"message":"\([^"]*\)".*/\1/p' )"
if [ "$m8p" = "$shipped" ]; then
    ok "(W8) a PLAIN outside path on a multi-root start keeps the shipped sentence (the fallback still guards plain paths)"
else
    no "(W8) plain outside path on a multi-root start: not refused with the shipped sentence — got: $( printf '%s' "${m8p:-$r8p}" | head -c 240 )"
fi

echo
if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "FAILURES"; fi
# Declared-row check: the W7 arms SKIP when curl is absent (2 rows), so the ceiling is EXPECTED_ROWS and the floor
# is EXPECTED_ROWS-2. Anything outside that band means an arm silently produced no decision — which reads exactly
# like a pass in the log — so it is a FAIL regardless of how the individual rows came out.
#
# This guard earned itself on its first run: it reported "emitted 14, expected 15" and the DECLARATION
# was what was wrong (7 arms x 2 = 14; I had miscounted the arms as 8 by treating W1/W2 as four rows).
# Kept as written — a count that disagrees with the log is the finding, whichever side is mistaken.
if command -v curl >/dev/null 2>&1; then lo=$EXPECTED_ROWS; else lo=$(( EXPECTED_ROWS - 2 )); fi
if [ "$rows" -lt "$lo" ] || [ "$rows" -gt "$EXPECTED_ROWS" ]; then
    echo "FAILURES: emitted $rows decision row(s), expected $lo..$EXPECTED_ROWS — an arm did not decide"
    exit 1
fi
[ "$fail" = 0 ] && exit 0 || exit 1
