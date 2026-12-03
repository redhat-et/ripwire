#!/usr/bin/env bash
# archinitcheck.sh — `ripwire <dir> --arch-init[=-]` (QD-COUPLING, owner 12-02): write, or bring up to date, the OPTIONAL
# .ripwire_arch_rules from the directory layout, never clobbering what the user wrote.
#   (A) a fresh write: exit 0, one `layer` line per top-level directory, comment lines on the grammar, and the file parses:
#       --arch reads it (no exit 1), and, committed with the next change, --quality-delta=HEAD~1..HEAD reads its layers
#       (coupling_modules="read", an at="module" row: the range form reads the target COMMIT, so the file must be in it).
#   (B) a rerun with nothing changed: the bytes are identical and the summary says unchanged, added=0.
#   (C) user edits survive a rerun: a hand-written deny line, comment and renamed layer stay verbatim and in order.
#   (D) a new directory: exactly one appended `layer` line, added=1, every earlier line unchanged.
#   (E) a removed directory: its layer is KEPT with a `# stale:` line above it (stale=1); restored, the stale line goes.
#   (F) a malformed file: exit 1, the parser's path:line on stderr, and the file byte-identical (hash before/after).
#   (G) the preview --arch-init=- prints the would-be file and writes nothing.
#   (H) determinism: two fresh writes of one layout are byte-identical.
#   (I) --help lists --arch-init and docs/COMMANDS.md has its entry.
#   (J) one top-level directory: its subdirectories are the layers, the directory itself last (the catch-all).
#
#   RIPWIRE_BIN=build/ripwire bash test/archinitcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "archinitcheck: BIN=$BIN"

put(){ mkdir -p "$( dirname "$1" )"; printf '%b' "$2" > "$1"; }
commit(){ git add -A >/dev/null && git -c user.name=t -c user.email=t@t commit -qm "$1"; }
newRepo(){ local r="$TMP/$1"; mkdir -p "$r" "$r.tmp"; ( cd "$r" && git init -q . ); printf '%s' "$r"; }
init(){ ( cd "$1" && TMPDIR="$1.tmp/" "$BIN" . --arch-init${2:-} --no-cache > "$1.out" 2> "$1.err" ); printf '%s' "$?"; }
hashOf(){ shasum -a 256 "$1" 2>/dev/null | cut -c1-64; }
layout(){
    put "$1/lib/hub.h" 'int hub();\n'; put "$1/app/a.c" '#include "../lib/hub.h"\nint a() { return hub(); }\n'
    put "$1/tools/t.c" 'int t() { return 0; }\n'
}
F=.ripwire_arch_rules

# ── (A) a fresh write ───────────────────────────────────────────────────────────────────────────────────
R="$( newRepo a )"; layout "$R"; ( cd "$R" && commit base ); rcA="$( init "$R" )"
nL="$( grep -cE '^layer (app = app/|lib = lib/|tools = tools/)$' "$R/$F" 2>/dev/null )"; nH="$( grep -c '^#   layer NAME = SUB' "$R/$F" 2>/dev/null )"
if [ "$rcA" = 0 ] && [ "$nL" = 3 ] && [ "$nH" = 1 ] && grep -q "added=3 stale=0 unchanged=0 layers=3" "$R.out"; then ok "(A) a fresh write: three layers, the grammar in comments, added=3"
else no "(A) rc=$rcA layers=$nL header=$nH out=$( cat "$R.out" ) err=$( cat "$R.err" )"; fi
arc=0; ( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --arch=$F --no-cache > "$R.arch" 2>&1 ) || arc=$?
if [ "$arc" != 1 ] && grep -q '<arch' "$R.arch"; then ok "(A) --arch parses the written file (exit $arc)"; else no "(A) --arch exit=$arc: $( head -c 300 "$R.arch" )"; fi
( cd "$R" && put app/b.c '#include "../lib/hub.h"\nint b() { return hub(); }\n' && put tools/u.c '#include "../lib/hub.h"\nint u() { return hub(); }\n' \
    && put tools/v.c '#include "../lib/hub.h"\nint v() { return hub(); }\n' && commit head \
    && TMPDIR="$R.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache > "$R.qd" 2>/dev/null )   # status: (A) needs the module row, so a failed run fails it
if grep -q 'coupling_modules="read"' "$R.qd" && grep -q 'at="module"' "$R.qd"; then ok "(A) --quality-delta reads its layers: coupling_modules=\"read\" and an at=\"module\" row"
else no "(A) qd modules: $( grep -o '<quality-delta [^>]*>' "$R.qd" | head -1 )"; fi

# ── (B) idempotent ──────────────────────────────────────────────────────────────────────────────────────
R="$( newRepo b )"; layout "$R"; init "$R" >/dev/null; h1="$( hashOf "$R/$F" )"; rcB="$( init "$R" )"; h2="$( hashOf "$R/$F" )"
if [ "$rcB" = 0 ] && [ -n "$h1" ] && [ "$h1" = "$h2" ] && grep -q "unchanged: added=0 stale=0 unchanged=3" "$R.out"; then ok "(B) a rerun with nothing changed is byte-identical and says unchanged"
else no "(B) rc=$rcB same=$( [ "$h1" = "$h2" ] && echo 1 || echo 0 ) out=$( cat "$R.out" )"; fi

# ── (C) user edits survive ──────────────────────────────────────────────────────────────────────────────
R="$( newRepo c )"; layout "$R"
put "$R/$F" '# mine\nlayer core = lib/ tools/\nlayer ui = app/\ndeny core -> ui   # the core never reaches up\n'
cp "$R/$F" "$TMP/c.before"; rcC="$( init "$R" )"
if [ "$rcC" = 0 ] && cmp -s "$TMP/c.before" "$R/$F" && grep -q "unchanged: added=0 stale=0 unchanged=2" "$R.out"; then ok "(C) a hand-written file whose layers cover the layout is kept byte for byte"
else no "(C) rc=$rcC out=$( cat "$R.out" ) diff=$( diff "$TMP/c.before" "$R/$F" | head -4 )"; fi

# ── (D) a new directory: one appended line ──────────────────────────────────────────────────────────────
put "$R/net/n.c" 'int n() { return 0; }\n'; rcD="$( init "$R" )"
if [ "$rcD" = 0 ] && [ "$( head -c "$( wc -c < "$TMP/c.before" )" "$R/$F" | cmp -s - "$TMP/c.before" && echo same )" = same ] \
    && [ "$( tail -n 1 "$R/$F" )" = 'layer net = net/' ] && [ "$( wc -l < "$R/$F" )" -eq $(( $( wc -l < "$TMP/c.before" ) + 1 )) ] && grep -q "updated: added=1" "$R.out"
then ok "(D) a new directory appends exactly one layer line (net) after the untouched user lines"
else no "(D) rc=$rcD out=$( cat "$R.out" ) tail=$( tail -n 2 "$R/$F" )"; fi

# ── (E) a removed directory: stale, kept; restored: unmarked ────────────────────────────────────────────
rm -rf "$R/net"; rcE="$( init "$R" )"
above="$( grep -B1 '^layer net = net/$' "$R/$F" | head -1 )"
if [ "$rcE" = 0 ] && grep -q '^layer net = net/$' "$R/$F" && [ "${above#\# stale:}" != "$above" ] && grep -q "stale=1" "$R.out"; then ok "(E) a layer that matches no file is kept under a # stale: line (stale=1)"
else no "(E) rc=$rcE out=$( cat "$R.out" ) above=[$above]"; fi
put "$R/net/n.c" 'int n() { return 0; }\n'; rcE2="$( init "$R" )"
if [ "$rcE2" = 0 ] && [ "$( grep -c '^# stale:' "$R/$F" )" = 0 ] && grep -q "stale=0" "$R.out"; then ok "(E) the directory back: the # stale: line is gone"
else no "(E) restored rc=$rcE2 stale lines=$( grep -c '^# stale:' "$R/$F" ) out=$( cat "$R.out" )"; fi

# ── (F) a malformed file is refused and untouched ───────────────────────────────────────────────────────
R="$( newRepo f )"; layout "$R"; put "$R/$F" 'layer core = lib/\nlayr ui = app/\n'; h1="$( hashOf "$R/$F" )"; rcF="$( init "$R" )"; h2="$( hashOf "$R/$F" )"
if [ "$rcF" = 1 ] && [ "$h1" = "$h2" ] && grep -q "$F:2: unrecognized keyword" "$R.err"; then ok "(F) a malformed file: exit 1, $F:2 named, the file's hash unchanged"
else no "(F) rc=$rcF same=$( [ "$h1" = "$h2" ] && echo 1 || echo 0 ) err=$( cat "$R.err" )"; fi

# ── (G) the preview writes nothing ──────────────────────────────────────────────────────────────────────
R="$( newRepo g )"; layout "$R"; rcG="$( init "$R" =- )"
if [ "$rcG" = 0 ] && [ ! -e "$R/$F" ] && grep -q '^layer lib = lib/$' "$R.out" && grep -q "preview, not written: added=3" "$R.err"; then ok "(G) --arch-init=- prints the would-be file and writes nothing"
else no "(G) rc=$rcG exists=$( [ -e "$R/$F" ] && echo 1 || echo 0 ) err=$( cat "$R.err" )"; fi

# ── (H) determinism ─────────────────────────────────────────────────────────────────────────────────────
R1="$( newRepo h1 )"; R2="$( newRepo h2 )"; layout "$R1"; layout "$R2"; init "$R1" >/dev/null; init "$R2" >/dev/null
if [ -s "$R1/$F" ] && cmp -s "$R1/$F" "$R2/$F"; then ok "(H) two fresh writes of one layout are byte-identical"; else no "(H) the two files differ"; fi

# ── (I) documented ──────────────────────────────────────────────────────────────────────────────────────
hI="$( "$BIN" --help 2>/dev/null | grep -c -- '--arch-init' )";   # status: (I) needs a count >= 1
 dI="$( grep -c -- '--arch-init' "$ROOT/docs/COMMANDS.md" )"
if [ "$hI" -ge 1 ] && [ "$dI" -ge 1 ]; then ok "(I) --help ($hI) and docs/COMMANDS.md ($dI) list --arch-init"; else no "(I) --help=$hI COMMANDS.md=$dI"; fi

# ── (J) one top-level directory: its subdirectories ─────────────────────────────────────────────────────
R="$( newRepo j )"; put "$R/src/core/c.c" 'int c();\n'; put "$R/src/ui/u.c" 'int u();\n'; put "$R/src/main.c" 'int main() { return 0; }\n'
rcJ="$( init "$R" )"; got="$( grep '^layer' "$R/$F" | tr '\n' '|' )"
if [ "$rcJ" = 0 ] && [ "$got" = 'layer core = src/core/|layer ui = src/ui/|layer src = src/|' ]; then ok "(J) one top-level directory: src/core, src/ui, then src/ as the catch-all"
else no "(J) rc=$rcJ layers=$got"; fi

if [ "$fail" = 0 ]; then echo "archinitcheck: ALL PASS"; exit 0; fi
echo "archinitcheck: SOME FAILED"; exit 1
