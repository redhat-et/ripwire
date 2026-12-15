#!/bin/bash
# assumedrooteditdisclosurecheck — the bare-stdio tier's out-of-workspace edit is DISCLOSED, never silent.
#
# WHY THIS GATE EXISTS. A bare `ripwire --mcp` serves the assumedRoot tier — the ONE stdio tier the edit pin
# never enters, because the pin gate arms on `!policy.defaultRoot.empty()` and a bare launch leaves defaultRoot
# empty. On that tier an edit verb naming a tree outside the launch cwd was applied with NOTHING in the response
# saying so: the envelope was ['jsonrpc','id','result'], and the receipt echoed the out-of-root target as
# `"root"`, which reads as routine. Every truncation and degrade in this codebase is disclosed; that write was not.
#
# THE CONTRACT:
#   • BARE tier, edit target OUTSIDE the launch cwd   → applied, and the envelope carries `_out_of_workspace`
#                                                       naming the CANONICAL directory written (never the
#                                                       request's spelling), the assumed root and the remedy
#   • BARE tier, edit target INSIDE  the launch cwd   → applied, and NO `_out_of_workspace`   (absence half)
#   • BARE tier, edit target outside via a `paths` WORKSPACE with a member outside → disclosed per member root
#   • STARTUP-ROOT tier, edit target outside          → still REFUSED -32602, victim byte-identical
#   • HTTP/pinned tier                                → still REFUSED (owned by auditregresscheck's A2 arms)
#   • READ verbs name any path on every tier          → still answered, no disclosure (over-block control)
#
# WHY BOTH HALVES ARE ASSERTED. Presence-only is the vacuity the mcp-token-hygiene round caught: a disclosure
# that is emitted unconditionally would pass a present-on-out-of-root assertion while telling every in-root
# caller it had left the workspace. So the ABSENCE on the in-root path is asserted at the same strength.
#
# THE RED BASELINE. On a build without the disclosure the bare-tier out-of-root edit applies and the envelope has
# no `_out_of_workspace` field at all. Six of the fifteen rows fail there — (A1) x3, (A3) x2, (A4) x1 — and the
# other nine pass: (A2) the ABSENCE half is green at base (a build that never emits the note cannot over-emit
# it), as are (A5) the untouched -32602 pin and (A6) the read path. That asymmetry IS the discrimination: the
# gate is red exactly on the rows that measure the missing disclosure, and green on the rows that measure what
# must not change. A2 failing here would instead mean the fix had started leaking into in-root edits.
# One of the nine is green only VACUOUSLY: (A4)'s key-shape row (no unit separator) holds at base because
# base prints no note at all, so it means nothing until (A4)'s presence row above it is green — read the pair
# together, never this row alone.
#
# Suite mechanics: invoked as `bash test/assumedrooteditdisclosurecheck.sh [BIN]`; RIPWIRE_BIN honoured.
# No git fixture is built here, so test/lib/clean-env.sh has nothing to clean — sourcing it anyway would be
# cargo, not hygiene (gitenvhermeticcheck's sweep targets gates that DO construct repos).

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }

fails=0
# The canonical suite ok(): a failed write of the PASS line must be COUNTED, not swallowed, and ok() always
# returns 0 — the gateexitcheck G1 contract (every ok() definition is run with stdout closed).
ok(){ printf '  PASS  %s\n' "$1" || { fails=$(( fails + 1 )); printf '  FAIL  could not write the PASS line for: %s\n' "$1"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$1"; fails=$(( fails + 1 )); }

# canonical spelling: the server names canonical paths, and a symlinked TMPDIR (GNU mktemp keeps its spelling) would not match
TMP="$( cd "$( mktemp -d )" && pwd -P )" || exit 2
trap 'rm -rf "$TMP"' EXIT

# ── fixture: A is the launch cwd, B a SIBLING tree (outside A), C a second sibling for the `paths` arm ─────
mkdir -p "$TMP/A" "$TMP/B" "$TMP/C"
printf 'int alpha( void ) { return 1; }\n'      > "$TMP/B/victim.c"
printf 'int sbe_uniq( void ) { return 7; }\n'   > "$TMP/B/uniq.c"
printf 'int sbe_cside( void ) { return 3; }\n'  > "$TMP/C/side.c"
printf 'int beta( void ) { return 2; }\n'       > "$TMP/A/local.c"

sha(){ shasum -a 256 "$1" 2>/dev/null | awk '{print $1}'; }

# one short-lived server per probe; $1=cwd, then the argv tail; stdin = the request lines. Last reply printed.
call(){ local cwd="$1"; shift; ( cd "$cwd" && printf '%s\n' "$@" | "$BIN" "${ARGS[@]}" 2>/dev/null | tail -1 ); }

init='{"jsonrpc":"2.0","id":1,"method":"initialize"}'
edit_body(){ printf '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"%s","arguments":%s}}' "$1" "$2"; }

# ── (A1) the bare tier, OUT-of-root edit: applied AND disclosed ─────────────────────────────────────────────
before="$( sha "$TMP/B/victim.c" )"
ARGS=( --mcp )
r="$( call "$TMP/A" "$init" "$( edit_body replace_symbol_body '{"path":"../B","file":"victim.c","symbol":"alpha","new_body":"int alpha( void ) { return 999999; }"}' )" )"
after="$( sha "$TMP/B/victim.c" )"

case "$r" in *'"result"'*) ok "(A1) bare tier: the out-of-root edit is APPLIED (the soft tier stays permissive — no capability deleted)";;
             *) no "(A1) bare tier: the out-of-root edit was refused — this gate pins disclosure, not a refusal: $( printf '%s' "$r" | head -c 180 )";; esac
[ "$before" != "$after" ] && ok "(A1) bare tier: the victim's bytes actually changed on disk (the edit is real, not a reported no-op)" \
                          || no "(A1) bare tier: the victim is byte-identical — the probe never reached a write"

# The request spelled the target `../B`; the sentence must name the directory that was written (the canonical
# path), never the request's spelling — a reader cannot tell which tree `../B` meant once it leaves the request.
case "$r" in *'_out_of_workspace'*'../B'*) no "(A1) bare tier: the disclosure echoes the request's spelling (../B) instead of the canonical directory written";;
             *'_out_of_workspace'*"$TMP/B"*) ok "(A1) bare tier: the envelope DISCLOSES the out-of-workspace edit, naming the canonical directory written (_out_of_workspace present)";;
             *'_out_of_workspace'*) no "(A1) bare tier: the disclosure does not name the directory written ($TMP/B): $( printf '%s' "$r" | head -c 200 )";;
             *) no "(A1) bare tier: NO disclosure on an out-of-workspace edit — the silent-application defect: $( printf '%s' "$r" | head -c 200 )";; esac

# the sentence must NAME the assumed root, not merely exist — a present-but-empty disclosure says nothing
case "$r" in *"$TMP/A"*) ok "(A1) bare tier: the disclosure NAMES the assumed root it judged against";;
             *) no "(A1) bare tier: the disclosure does not name the assumed root ($TMP/A) — a caller cannot tell what it left";; esac

# the remedy must be the SHIPPED vocabulary, not a second one (the refusal-reuse constraint)
case "$r" in *'start the server on the tree you mean to edit'*) ok "(A1) bare tier: the disclosure carries the shipped remedy sentence";;
             *) no "(A1) bare tier: the disclosure invents its own remedy wording instead of reusing the refusal family";; esac

# ── (A2) the bare tier, IN-root edit: applied, and the disclosure is ABSENT (the vacuity half) ───────────────
ARGS=( --mcp )
r2="$( call "$TMP/A" "$init" "$( edit_body replace_symbol_body '{"path":".","file":"local.c","symbol":"beta","new_body":"int beta( void ) { return 4242; }"}' )" )"
case "$r2" in *'"result"'*) ok "(A2) bare tier: the in-root edit is APPLIED";;
              *) no "(A2) bare tier: the in-root edit was refused — the fix over-blocks: $( printf '%s' "$r2" | head -c 180 )";; esac
case "$r2" in *'_out_of_workspace'*) no "(A2) bare tier: an IN-root edit carries _out_of_workspace — the disclosure is unconditional, so it tells every routine caller it left the workspace";;
              *) ok "(A2) bare tier: the disclosure is ABSENT on the in-root edit (both halves asserted, not presence-only)";; esac

# ── (A3) all THREE edit verbs disclose, not just the one the probe used ─────────────────────────────────────
for spec in "insert_before_symbol|text" "insert_after_symbol|text"; do
    verb="${spec%%|*}"; field="${spec##*|}"
    printf 'int alpha( void ) { return 1; }\n' > "$TMP/B/victim.c"
    ARGS=( --mcp )
    r3="$( call "$TMP/A" "$init" "$( edit_body "$verb" '{"path":"../B","file":"victim.c","symbol":"alpha","'"$field"'":"// probe\n"}' )" )"
    case "$r3" in *'_out_of_workspace'*) ok "(A3) bare tier: $verb discloses an out-of-workspace edit";;
                  *) no "(A3) bare tier: $verb does NOT disclose — the arm is per-verb, not in the edit verbs' one exit: $( printf '%s' "$r3" | head -c 160 )";; esac
done

# ── (A4) a `paths` WORKSPACE with a member outside the assumed root is disclosed per MEMBER root ────────────
# A workspace KEY is "root1\x1froot2\x1f" — not a filesystem path — so a key-blind containment test would call
# every multi-root edit "outside" (true, but vacuously) or miss the outside member entirely. The assertion is
# that the member actually outside is the one NAMED.
printf 'int sbe_uniq( void ) { return 7; }\n' > "$TMP/B/uniq.c"
ARGS=( --mcp )
r4="$( call "$TMP/A" "$init" "$( edit_body replace_symbol_body '{"paths":["'"$TMP/B"'","'"$TMP/C"'"],"symbol":"sbe_uniq","new_body":"int sbe_uniq( void ) { return 2000; }"}' )" )"
case "$r4" in *'"result"'*) ok "(A4) bare tier: the paths[] workspace edit is APPLIED (A11's multi-root capability survives — a refusal here would delete it)";;
              *) no "(A4) bare tier: the paths[] edit was refused — the fix took the cross-tree A11 form away from the one tier that still allows it: $( printf '%s' "$r4" | head -c 180 )";; esac
case "$r4" in *'_out_of_workspace'*"$TMP/B"*) ok "(A4) bare tier: the disclosure names the out-of-workspace MEMBER root (B), not the synthetic key";;
              *) no "(A4) bare tier: no per-member disclosure on a paths[] workspace — the key is not a path, so containment was judged against the wrong thing: $( printf '%s' "$r4" | head -c 200 )";; esac

# THE VACUITY A MUTATION RUN FOUND. The arm above is NOT enough on its own: the
# generic fallback in mcpEditOutOfAssumedRootNote prints `path`, and for a workspace request `path` IS the
# key "B<US>C<US>" — which CONTAINS each member's path verbatim. So `*"$TMP/B"*` matches even when the
# per-member branch has been deleted entirely: reverting that branch left this arm green (that mutant passed the
# gate, gate rc=0, 0 FAIL rows). Assert the thing the key-blind form CANNOT produce — a single member root
# with NO unit separator. A per-member sentence never carries one; a dumped key always does.
case "$r4" in *'u001f'*|*$'\x1f'*) no "(A4) bare tier: the disclosure echoes the synthetic workspace KEY (unit separators present) — containment was judged against the key, not the member roots: $( printf '%s' "$r4" | head -c 200 )";;
              *) ok "(A4) bare tier: the disclosure names ONE member root, not the key (no unit separator) — the per-member branch is load-bearing, not the generic fallback";; esac

# ── (A5) the STARTUP-ROOT tier still REFUSES -32602 with the shipped wording, target untouched ─────────────
# The byte-identity half is asserted on the file the edit NAMES (C/side.c), not on some file in the launch
# tree: a refusal that still reached a write is exactly what the refusal contract forbids, and a gate that
# only greps the error code cannot see it.
printf 'int sbe_cside( void ) { return 3; }\n' > "$TMP/C/side.c"
before="$( sha "$TMP/C/side.c" )"
ARGS=( "$TMP/B" --mcp )
r5="$( call "$TMP/B" "$init" "$( edit_body replace_symbol_body '{"path":"../C","file":"side.c","symbol":"sbe_cside","new_body":"int sbe_cside( void ) { return 9; }"}' )" )"
after="$( sha "$TMP/C/side.c" )"
case "$r5" in *'-32602'*'path outside workspace; start the server on that root or pass an absolute in-root path'*)
               ok "(A5) startup-root tier: still REFUSED -32602 with the shipped wording (the fix did not disturb the pinned tier)";;
          *)   no "(A5) startup-root tier: the refusal changed or vanished — the startup-root pin in dispatchMcpLine was disturbed: $( printf '%s' "$r5" | head -c 200 )";; esac
[ "$before" = "$after" ] && ok "(A5) startup-root tier: the refused edit left the named file byte-identical (a refusal that still wrote is not a refusal)" \
                         || no "(A5) startup-root tier: the file CHANGED under a -32602 refusal — the refusal contract is broken"

# ── (A6) READ verbs still name any path (the over-block control) ───────────────
ARGS=( --mcp )
r6="$( call "$TMP/A" "$init" '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_symbol","arguments":{"path":"../B","symbol":"alpha"}}}' )"
case "$r6" in *'"result"'*) ok "(A6) read verbs: an off-root read still ANSWERS on the bare tier (no over-block)";;
              *) no "(A6) read verbs: an off-root read was refused — the disclosure leaked into the read path: $( printf '%s' "$r6" | head -c 180 )";; esac

echo
[ "$fails" = 0 ] && { echo "ALL PASS"; exit 0; } || { echo "FAILURES: $fails"; exit 1; }
