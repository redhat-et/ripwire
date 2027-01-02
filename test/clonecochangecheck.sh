#!/usr/bin/env bash
# clonecochangecheck.sh — --clones' cochange="C/T" column (src/clonecochange.h): of the last cochange_window= first-parent commits,
# T changed at least one member's LINES and C changed two or more. A report, never a gate (research plan 2026-12-18, Q10).
#
# Fixture: one git repo, one Python file holding the clone pair f / g with an unrelated function h and a top-level `-- 1` between them.
#   c1  writes the file                          the birth of both members: not an edit, not counted
#   c2  edits f and g                            together 1, touched 1
#   c3  edits f                                  touched 2
#   c4  inserts lines at the top                 shifts both spans, touches neither
#   c5  edits h (between f and g)                touches neither: LINE-level, where a file-level rate would count it
#   c6  turns `-- 1` into `++ 1`, edits g        touched 3. The hunk prints `--- 1` and `+++ 1`: a parser that read those as
#                                                file headers would drop g's hunk after them
#   c7  edits f and g                            together 2, touched 4
#   working tree: lines inserted at the top, f edited, uncommitted — not a commit, so not counted; spans must map through it
#   (A) the pair's row says cochange="2/4" and the root cochange_window="7"
#   (B) the same file outside git: no cochange= and no cochange_window= (the column needs history)
#   (C) two runs byte-identical
#   (D) PREMISE: the pair is one type-2 row (the column has a row to sit on)
#
# THE SPELLING (CodeRabbit on #1072). One more fixture, f / h / g / k in that order, so g sits between h and k:
#   p1 writes the file (birth) · p2 edits f and g (together 1, touched 1) · p3 edits h and k, around g (touches neither)
#   working tree: three lines inserted at the top, uncommitted, so the working-tree read must join the file too
# Every copy must say cochange="1/1"; each differs from the plain one (S0) in ONE way that used to break a read:
#   (S1) the file is `with space.py`: git ends its header with a TAB, which the join kept - a silent 0/0
#   (S2) diff.noprefix=true: `+++ m.py` with no b/ - every edit dropped, a silent 0/0
#   (S3) diff.interHunkContext=20: -U0 does not override it, p3's two hunks fuse over g and g reads as edited - 1/2
#   (S4) the name holds a TAB: git C-quotes it (`+++ "b/tab\there.py"`) - a silent 0/0
#   (S5) the name holds `"` and a backslash: quoted as \" and \\ - a silent 0/0
#   (S6) the name holds byte 0x01: quoted as three-digit octal \001 - a silent 0/0
#   (S4-S6 are skipped where the filesystem refuses the name)
#
# THE BUDGET (CodeRabbit on #1072, Major). Every read keeps the history walk's two clocks; a git SHIM on PATH sleeps 30 s in one read.
# A behavioural outcome, not a speed budget: the verdict bound is 15 s against a 2-3 s clock, and the run's own alarm is 25 s.
#   (T1) the history read (`log ... -U0`) silent past RIPWIRE_GIT_WALK_SILENCE_SECONDS=2: cut, cochange_unread="1", the row still served
#   (T2) the working-tree read (`diff ... --unified=0`) silent: the same
#   (T3) the window read (`rev-list --first-parent`) silent: the same
#   (T4) the silence clock off (0) and RIPWIRE_GIT_WALK_SECONDS=3: the total backstop cuts the history read
#   (T5) a partial clone (--filter=blob:none) is not asked: no `log ... -U0` spawned, cochange_unread="1"
#
# Usage: test/clonecochangecheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" clonecochangecheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "clonecochangecheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c core.autocrlf=false )

# write the file: $1 top lines, $2 f's constant, $3 g's constant, $4 h's constant, $5 1 = the `-- 1` line, 0 = `++ 1` in its place
write() {
    local top="$1" fc="$2" gc="$3" hc="$4" dash="$5"
    {
        for (( i = 0; i < top; i++ )); do echo "# header line $i"; done
        cat <<EOF
def f(items, rate):
    total = 0
    for item in items:
        if item.count > 0:
            total += item.price * item.count
    return round(total * rate, $fc)


def h(xs):
    return [x * $hc for x in xs]
EOF
        if [ "$dash" = 1 ]; then echo "-- 1"; else echo "++ 1"; fi
        cat <<EOF


def g(rows, factor):
    acc = 0
    for row in rows:
        if row.count > 0:
            acc += row.price * row.count
    return round(acc * factor, $gc)
EOF
    } > "$R/m.py"
}
R="$TMP/repo"; mkdir -p "$R"; "${G[@]}" -C "$R" init -q
c(){ "${G[@]}" -C "$R" add -A && "${G[@]}" -C "$R" commit -q -m "$1"; }
write 0 2 2 3 1; c c1
write 0 3 3 3 1; c c2
write 0 4 3 3 1; c c3
write 5 4 3 3 1; c c4
write 5 4 3 7 1; c c5
write 5 4 5 7 0; c c6
write 5 6 6 7 0; c c7
write 8 9 6 7 0          # the working tree: shifted and f edited, uncommitted

out="$( "$BIN" "$R" --clones 2>/dev/null )"
row="$( printf '%s' "$out" | grep -o '<group type="2"[^>]*>' | head -1 )"
if [ -n "$row" ]; then ok "(D) premise: f | g is a type-2 row"
else no "(D) premise: no type-2 row for f | g: $( printf '%s' "$out" | grep -o '<clones [^>]*>' )"; fi
case "$row" in
    *'cochange="2/4"'*) ok "(A) cochange=\"2/4\": 2 commits edited both, 4 edited one or more (birth, shift, h and the working tree not counted)";;
    *)                  no "(A) expected cochange=\"2/4\": $row";;
esac
win="$( printf '%s' "$out" | grep -o '<clones [^>]*>' | grep -o 'cochange_window="[0-9]*"' )"
if [ "$win" = 'cochange_window="7"' ]; then ok "(A) cochange_window=\"7\" (the whole 7-commit history)"
else no "(A) expected cochange_window=\"7\", got '${win}'"; fi
if printf '%s' "$out" | grep -q 'cochange_unread'; then no "(A) cochange_unread on a readable history"
else ok "(A) no cochange_unread"; fi

N="$TMP/nogit"; mkdir -p "$N"; cp "$R/m.py" "$N/"
outn="$( "$BIN" "$N" --clones 2>/dev/null )"
if printf '%s' "$outn" | grep -q '<group type="2"'; then
    if printf '%s' "$outn" | grep -qE ' cochange="| cochange_window=| cochange_unread='; then no "(B) a tree outside git carries the column"
    else ok "(B) outside git: the row is there, the column is not"; fi
else no "(B) premise: no type-2 row outside git"; fi

"$BIN" "$R" --clones > "$TMP/r1" 2>/dev/null; "$BIN" "$R" --clones > "$TMP/r2" 2>/dev/null
if ! grep -q ' cochange="' "$TMP/r1"; then no "(C) premise: the run compared carries no cochange= row"
elif cmp -s "$TMP/r1" "$TMP/r2"; then ok "(C) two runs byte-identical, cochange= rows included"
else no "(C) two runs differ"; fi

# ── THE SPELLING ─────────────────────────────────────────────────────────────────────────────────────────────────────────────
# writep <file> <top> <f> <h> <g> <k> - f, h, g, k in that order; g is short, so h's and k's edits sit within 20 lines of each other
writep() {
    local file="$1" top="$2" fc="$3" hc="$4" gc="$5" kc="$6"
    {
        for (( i = 0; i < top; i++ )); do echo "# header line $i"; done
        cat <<EOF
def f(items, rate):
    total = 0
    for item in items:
        if item.count > 0:
            total += item.price * item.count
    return round(total * rate, $fc)


def h(xs):
    return [x * $hc for x in xs]


def g(rows, factor):
    acc = 0
    for row in rows:
        if row.count > 0:
            acc += row.price * row.count
    return round(acc * factor, $gc)


def k(ys):
    return [y + $kc for y in ys]
EOF
    } > "$file"
}
# spelled <label> <file name> [git config key value] - build the fixture and print its type-2 row (nothing when the name is refused)
spelled() {
    local label="$1" name="$2" key="${3:-}" value="${4:-}" P="$TMP/spell-$1"
    mkdir -p "$P" && "${G[@]}" -C "$P" init -q || return 0
    [ -z "$key" ] || "${G[@]}" -C "$P" config "$key" "$value"
    { writep "$P/$name" 0 3 3 3 3 && [ -f "$P/$name" ]; } 2>/dev/null || return 0
    "${G[@]}" -C "$P" add -A && "${G[@]}" -C "$P" commit -q -m p1
    writep "$P/$name" 0 4 3 4 3; "${G[@]}" -C "$P" commit -q -am p2
    writep "$P/$name" 0 4 5 4 5; "${G[@]}" -C "$P" commit -q -am p3
    writep "$P/$name" 3 4 5 4 5
    "$BIN" "$P" --clones 2>/dev/null | grep -o '<group type="2"[^>]*>' | head -1
}
plain="$( spelled S0 m.py )"
case "$plain" in
    *'cochange="1/1"'*) ok "(S0) premise: the plain copy says cochange=\"1/1\" (p3 edits around g, not in it)";;
    *)                  no "(S0) premise: the plain copy should say cochange=\"1/1\": ${plain:-no type-2 row}";;
esac
TABNAME="$( printf 'tab\there.py' )"; QUOTENAME="$( printf 'q"b%ss.py' '\' )"; OCTNAME="$( printf 'ctl\001x.py' )"
for arm in 'S1|with space.py||' 'S2|m.py|diff.noprefix|true' 'S3|m.py|diff.interHunkContext|20' "S4|$TABNAME||" "S5|$QUOTENAME||" "S6|$OCTNAME||"; do
    label="${arm%%|*}"; rest="${arm#*|}"; name="${rest%%|*}"; rest="${rest#*|}"; key="${rest%%|*}"; value="${rest#*|}"
    row="$( spelled "$label" "$name" "$key" "$value" )"
    if [ ! -e "$TMP/spell-$label/$name" ]; then ok "($label) skipped: this filesystem refuses the file name"; continue; fi
    case "$row" in
        *'cochange="1/1"'*) ok "($label) '${name}'${key:+ under $key=$value}: cochange=\"1/1\"";;
        *)                  no "($label) '${name}'${key:+ under $key=$value}: expected cochange=\"1/1\": ${row:-no type-2 row}";;
    esac
done

# ── THE BUDGET ───────────────────────────────────────────────────────────────────────────────────────────────────────────────
command -v perl >/dev/null 2>&1 || no "(T) perl is required for the per-run alarm"
REALGIT="$( command -v git )"
SHIM="$TMP/shim"; mkdir -p "$SHIM"
cat > "$SHIM/git" <<SH
#!/bin/sh
[ -n "\${SHIM_LOG:-}" ] && printf '%s\n' "\$*" >> "\$SHIM_LOG"
case " \$* " in *" log "*" -U0 "*) [ -n "\${STALL_LOG:-}" ] && sleep "\$STALL_LOG" ;; esac
case " \$* " in *" diff "*" --unified=0 "*) [ -n "\${STALL_DIFF:-}" ] && sleep "\$STALL_DIFF" ;; esac
case " \$* " in *" rev-list --first-parent "*) [ -n "\${STALL_REVLIST:-}" ] && sleep "\$STALL_REVLIST" ;; esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIM/git"
# stalled <root> <env assignment>... - one --clones run under the shim and a 25 s alarm; sets $rc, $secs and $sout
stalled() {
    local root="$1"; shift
    local t0; t0=$( date +%s )
    sout="$( PATH="$SHIM:$PATH" env "$@" perl -e 'alarm shift; exec @ARGV' 25 "$BIN" "$root" --clones 2>/dev/null )"; rc=$?
    secs=$(( $( date +%s ) - t0 ))
}
# cutok <label> <what> - the run ended inside the bound, said cochange_unread, and kept the row without a count
cutok() {
    local label="$1" what="$2" r
    r="$( printf '%s' "$sout" | grep -o '<group type="2"[^>]*>' | head -1 )"
    if [ "$rc" = 0 ] && [ "$secs" -lt 15 ] && printf '%s' "$sout" | grep -q 'cochange_unread="1"' && [ -n "$r" ] \
       && ! printf '%s' "$r" | grep -q ' cochange='; then
        ok "($label) $what: cut in ${secs}s, cochange_unread=\"1\", the row served without a count"
    else
        no "($label) $what: rc=$rc ${secs}s unread=$( printf '%s' "$sout" | grep -c 'cochange_unread' ) row='${r}'"
    fi
}
stalled "$R"
if [ "$rc" = 0 ] && printf '%s' "$sout" | grep -q 'cochange="2/4"'; then ok "(T0) live: the shim passes an unstalled run through (cochange=\"2/4\")"
else no "(T0) live: the shim run is not the plain answer (rc=$rc)"; fi
stalled "$R" STALL_LOG=30 RIPWIRE_GIT_WALK_SILENCE_SECONDS=2;     cutok T1 "history read silent"
stalled "$R" STALL_DIFF=30 RIPWIRE_GIT_WALK_SILENCE_SECONDS=2;    cutok T2 "working-tree read silent"
stalled "$R" STALL_REVLIST=30 RIPWIRE_GIT_WALK_SILENCE_SECONDS=2; cutok T3 "window read silent"
stalled "$R" STALL_LOG=30 RIPWIRE_GIT_WALK_SILENCE_SECONDS=0 RIPWIRE_GIT_WALK_SECONDS=3; cutok T4 "silence off, the 3 s backstop"

# (T5) a partial clone: the history is never asked for
"${G[@]}" -C "$R" config uploadpack.allowFilter true
PC="$TMP/partial"
if "${G[@]}" clone -q --filter=blob:none "file://$R" "$PC" 2>/dev/null && [ -n "$( "${G[@]}" -C "$PC" config --get remote.origin.promisor )" ]; then
    cp "$R/m.py" "$PC/m.py"   # the same dirty working tree
    : > "$TMP/shim.log"
    stalled "$PC" SHIM_LOG="$TMP/shim.log"
    if [ "$rc" = 0 ] && printf '%s' "$sout" | grep -q 'cochange_unread="1"' && ! grep -qE '(^| )log .*-U0' "$TMP/shim.log" \
       && printf '%s' "$sout" | grep -q '<group type="2"'; then
        ok "(T5) partial clone: no log -U0 spawned, cochange_unread=\"1\", the row still served"
    else
        no "(T5) partial clone: rc=$rc unread=$( printf '%s' "$sout" | grep -c 'cochange_unread' ) log -U0 spawns=$( grep -cE '(^| )log .*-U0' "$TMP/shim.log" )"
    fi
else
    ok "(T5) skipped: this git cannot make a --filter=blob:none clone of a local repo"
fi

if [ "$fail" -eq 0 ]; then echo "clonecochangecheck: PASS"; exit 0; fi
echo "clonecochangecheck: FAIL"; exit 1
