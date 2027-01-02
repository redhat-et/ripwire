#!/usr/bin/env bash
# prefixbudgetcheck.sh — the per-session PREFIX ripwire adds to every Claude Code session stays inside its byte budget, and
# still carries the words that route the classes where ripwire pays.
#
# The prefix (lane PREFIX-DIET, 2026-11-29) is what a Claude Code session holds before its first tool call, whether or not it
# ever calls ripwire: the skill listing (one "- name: description" line per installed skill; a body loads only when the skill
# is invoked) and the CLAUDE.md block `ripwire wrap claude` prints. L4 (60 live session pairs) measured it at +3,648 tokens
# on the first request of every session, the same order as the whole per-session saving, and measured where ripwire pays:
# blast-radius (10.5 net calls avoided), orient (6.7), change-risk (4.7). The diet shortened both parts; this gate holds:
#   (A) premise: the skills the installer would activate are counted, and the gate FAILS on zero (COMMON_RULES GATE-CONTRACT 7);
#   (B) the ON budget: skill listing bytes and wrap block bytes, each at or under its ceiling;
#   (C) each paying class's trigger words are present in the ON prefix, and the check goes red when one is removed;
#   (D) the OFF arm: RIPWIRE_PREFIX_FULL=1 `ripwire wrap claude` prints the pre-diet block byte-for-byte (sha256 pinned), and
#       it differs from the ON block (GATE-CONTRACT 1: the switch does something);
#   (E) the installer's OFF arm: skills/install.sh --prefix-full installs every skill with its pre-diet description, and a
#       plain re-run returns to the slim descriptions.
#
#   test/prefixbudgetcheck.sh   |   RIPWIRE_BIN=asan/ripwire test/prefixbudgetcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-$ROOT/build/ripwire}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
SKILLS="$ROOT/skills"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
# The ON arms measure the default: an exported RIPWIRE_PREFIX_FULL (the OFF switch) would turn B, C, D and E's plain re-run
# into the pre-diet text. The OFF arms set it explicitly per command.
unset RIPWIRE_PREFIX_FULL
unset RIPWIRE_NO_LOCATOR_ROUTE   # it drops the locator sentences from the block (locatorRouteOn), so D's pinned pre-diet sha would miss
fail=0
ok() { echo "  ok   $*"; }
no() { echo "  FAIL $*"; fail=1; }

# Ceilings. The pre-diet prefix (main 9c53d4283) was 5,442 B of ripwire listing lines + a 3,934 B block = 9,376 B (L4 trace
# audit: 2.57 B per token, so 3,648 tokens). The ceilings sit about 2 % over the diet text: room for a word, not a paragraph.
LISTING_MAX=1330   # WORKFLOW-TEXT-DIET (2026-12-06): 8 listed skills (was 16 skills, 4,436 B, ceiling 4450). Routing complement
                   # restore (owner 12-06, v2): 1,306 B, inside the 1,311 B listing the L4 slice measured for the shipped arm
BLOCK_MAX=2600
FULL_BLOCK_SHA=d9e78a3b0e386d31845cf8297f683f654a732a1a083f572dabfbf7ac07864828
FULL_BLOCK_BYTES=4050   # the pre-diet block with its Legend posture line as of LEGEND-FULL-LEAK (f3588be87); 3,934 B before it

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" prefixbudgetcheck   # a binary that cannot run fails every arm: stop before them

# listing DIR [lines] — the bytes Claude Code's skill listing spends on DIR's ripwire skills: "- NAME: DESC\n" per
# non-contributor skill, DESC whitespace-normalized as a client renders a folded block scalar. Prints "count bytes", or with
# `lines` the listing lines themselves (the text arm C searches).
listing()
{
    python3 - "$1" "${2:-}" <<'PY'
import os, re, sys
root = sys.argv[1]; wantLines = sys.argv[2] == 'lines'; n = b = 0
for name in sorted(os.listdir(root)):
    p = os.path.join(root, name, 'SKILL.md')
    if not name.startswith('ripwire-') or not os.path.isfile(p):
        continue
    s = open(p, encoding='utf-8').read()
    if not s.startswith('---\n'):
        continue
    fm = s[4:s.find('\n---', 4)]
    if re.search(r'^audience: contributor', fm, re.M) or re.search(r'^disable-model-invocation:[ \t]*true[ \t]*$', fm, re.M):
        continue   # Claude Code leaves a disable-model-invocation skill out of the listing (WORKFLOW-TEXT-DIET hides 8 of 16)
    m = re.search(r'^description:[ \t]*(>[-+]?)?[ \t]*(.*)\n((?:[ \t]+.*\n?)*)', fm + '\n', re.M)
    if not m:
        continue
    d = ' '.join((m.group(2) + ' ' + m.group(3)).split())
    line = f'- {name}: {d}\n'
    n += 1; b += len(line.encode())
    if wantLines:
        sys.stdout.write(line)
if not wantLines:
    print(n, b)
PY
}
# block — the body `ripwire wrap claude` asks the user to paste (the lines between the paste fences)
block() { "$BIN" wrap claude 2>/dev/null | sed -n '/^# --- paste into CLAUDE.md ---$/,/^# --- end paste ---$/p' | sed '1d;$d'; }   # status: the block text is compared by the caller; a failed wrap prints nothing and the budget arm goes red

echo "=== A. premise: the skills the installer activates are counted ==="
read -r nSkills listBytes < <( listing "$SKILLS" )
[ "${nSkills:-0}" -gt 0 ] \
    && ok "A: counted ${nSkills} installable ripwire skills" \
    || no "A: counted ZERO installable ripwire skills under $SKILLS — the budget below would pass vacuously"

echo "=== B. the ON prefix fits its budget ==="
block >"$TMP/on"
onBytes="$( wc -c <"$TMP/on" | tr -d ' ' )"
[ "$onBytes" -gt 0 ] || no "B: \`ripwire wrap claude\` printed an empty CLAUDE.md block"
[ "${listBytes:-999999}" -le "$LISTING_MAX" ] \
    && ok "B: skill listing ${listBytes} B over ${nSkills} skills (ceiling ${LISTING_MAX}; pre-diet 5,442)" \
    || no "B: skill listing ${listBytes} B exceeds the ${LISTING_MAX} B ceiling — a description grew back"
[ "$onBytes" -le "$BLOCK_MAX" ] \
    && ok "B: CLAUDE.md block ${onBytes} B (ceiling ${BLOCK_MAX}; pre-diet ${FULL_BLOCK_BYTES})" \
    || no "B: CLAUDE.md block ${onBytes} B exceeds the ${BLOCK_MAX} B ceiling"
echo "    prefix total $(( listBytes + onBytes )) B (pre-diet 9,376 B)"

echo "=== C. the paying classes keep their routing words ==="
# class|word: each word must appear in the ON prefix (block + every installable skill description). The block carries the
# commands agents run (L4: the Skill tool was invoked in 1 of 54 sessions); the descriptions carry the skill routing.
cat >"$TMP/triggers" <<'EOF'
blast-radius|--impact=SYM
blast-radius|--callers=SYM
blast-radius|--uses=SYM
blast-radius|Is it safe to change X
blast-radius|blast radius
orient|--for="<task in words>"
orient|Orient on a task
orient|how does X work
orient|Landing COLD
orient|--pack-task=
change-risk|--edit-check=SYM
change-risk|--test-gate
change-risk|--quality-delta
change-risk|Merge-SAFETY
change-risk|tests to run
EOF
# Only what the session prefix holds: the block and the listing lines. Skill BODIES (loaded on invoke) and contributor skills
# (not listed) would let a trigger word that left its description pass on a body occurrence (CodeRabbit #911).
{ cat "$TMP/on"; listing "$SKILLS" lines; } >"$TMP/prefix_on"
# triggers_missing TEXTFILE — prints each class|word absent from TEXTFILE; prints how many it checked on stderr
triggers_missing()
{
    _n=0
    while IFS='|' read -r _c _w; do
        [ -n "$_w" ] || continue
        _n=$(( _n + 1 ))
        grep -qF -- "$_w" "$1" || echo "$_c|$_w"
    done <"$TMP/triggers"
    echo "$_n" >&2
}
missing="$( triggers_missing "$TMP/prefix_on" 2>"$TMP/nchecked" )"
nChecked="$( cat "$TMP/nchecked" )"
[ "${nChecked:-0}" -gt 0 ] || no "C: checked ZERO trigger words"
[ -z "$missing" ] \
    && ok "C: all ${nChecked} trigger words for blast-radius / orient / change-risk are in the ON prefix" \
    || no "C: trigger words missing from the ON prefix: $( printf '%s' "$missing" | tr '\n' ' ' )"
# the check can go red: drop one word per class from a copy and every class must be reported
sed -e 's/--impact=SYM/--impact/g' -e 's/Landing COLD/Landing/g' -e 's/--edit-check=SYM/--edit-check/g' "$TMP/prefix_on" >"$TMP/prefix_cut"
cut="$( triggers_missing "$TMP/prefix_cut" 2>/dev/null )"
printf '%s\n' "$cut" | grep -q '^blast-radius|' && printf '%s\n' "$cut" | grep -q '^orient|' && printf '%s\n' "$cut" | grep -q '^change-risk|' \
    && ok "C: a prefix with one word cut per class is reported for all three classes (the check can go red)" \
    || no "C: cutting a trigger word did not turn the check red: '$cut'"

echo "=== D. the OFF arm: RIPWIRE_PREFIX_FULL=1 prints the pre-diet block ==="
RIPWIRE_PREFIX_FULL=1 "$BIN" wrap claude 2>/dev/null | sed -n '/^# --- paste into CLAUDE.md ---$/,/^# --- end paste ---$/p' | sed '1d;$d' >"$TMP/off"   # status: an empty OFF block fails the byte-for-byte compare below
offBytes="$( wc -c <"$TMP/off" | tr -d ' ' )"
offSha="$( shasum -a 256 "$TMP/off" | awk '{print $1}' )"
echo "    switch: RIPWIRE_PREFIX_FULL=1 (env of \`ripwire wrap claude\`); OFF ${offBytes} B sha256 ${offSha}"
[ "$offBytes" -eq "$FULL_BLOCK_BYTES" ] && [ "$offSha" = "$FULL_BLOCK_SHA" ] \
    && ok "D: the OFF block is the pre-diet text byte-for-byte (${FULL_BLOCK_BYTES} B, sha256 pinned)" \
    || no "D: the OFF block is ${offBytes} B sha256 ${offSha}, not the pre-diet ${FULL_BLOCK_BYTES} B text"
cmp -s "$TMP/on" "$TMP/off" \
    && no "D: ON and OFF blocks are byte-identical — the switch does nothing" \
    || ok "D: ON (${onBytes} B) and OFF (${offBytes} B) blocks differ"

# an EMPTY RIPWIRE_PREFIX_FULL is off in both places (src/wrap.h prefixFullOn, skills/install.sh): the diet block here, slim skills in E
RIPWIRE_PREFIX_FULL= "$BIN" wrap claude 2>/dev/null | sed -n '/^# --- paste into CLAUDE.md ---$/,/^# --- end paste ---$/p' | sed '1d;$d' >"$TMP/empty"   # status: compared with the ON block below
[ "$onBytes" -gt 0 ] && cmp -s "$TMP/on" "$TMP/empty" \
    && ok "D: RIPWIRE_PREFIX_FULL= (empty) prints the diet block, as unset" \
    || no "D: RIPWIRE_PREFIX_FULL= (empty) prints $( wc -c <"$TMP/empty" | tr -d ' ' ) B, not the ${onBytes} B diet block"

echo "=== E. the installer's OFF arm: --prefix-full installs the pre-diet descriptions ==="
RIPWIRE_NO_LOCATOR_AGENT=1 bash "$SKILLS/install.sh" --prefix-full "$TMP/inst" >"$TMP/inst_full.log" 2>&1; rcF=$?
read -r nFull fullBytes < <( listing "$TMP/inst" )
want="$( awk -F'\t' '!/^#/ && NF == 2 { n++; b += length("- " $1 ": " $2 "\n") } END { print n + 0 }' "$SKILLS/PREFIX_FULL_DESCRIPTIONS.tsv" )"
# The OFF arm lists every skill (the copy drops disable-model-invocation), so it lists more than the ON arm's ${nSkills}.
[ "$rcF" -eq 0 ] && [ "${nFull:-0}" -gt 0 ] && [ "$nFull" -ge "$nSkills" ] && [ "$nFull" -eq "$want" ] \
    && ok "E: --prefix-full listed ${nFull} skills (rc 0; ON lists ${nSkills}), one per line of PREFIX_FULL_DESCRIPTIONS.tsv" \
    || no "E: --prefix-full rc=${rcF}, listed ${nFull:-0} skills, expected ${want} file lines (at least the ${nSkills} ON lists)"
bad=0
while IFS="$( printf '\t' )" read -r name desc; do
    case "$name" in '#'*|'') continue ;; esac
    grep -qF -- "$desc" "$TMP/inst/$name/SKILL.md" 2>/dev/null || { bad=$(( bad + 1 )); echo "    not the pre-diet text: $name"; }
done <"$SKILLS/PREFIX_FULL_DESCRIPTIONS.tsv"
[ "$bad" -eq 0 ] && [ "${fullBytes:-0}" -gt "${listBytes:-0}" ] \
    && ok "E: every installed description is its pre-diet line (listing ${fullBytes} B OFF vs ${listBytes} B ON)" \
    || no "E: ${bad} installed descriptions differ from PREFIX_FULL_DESCRIPTIONS.tsv (listing ${fullBytes:-?} B OFF vs ${listBytes} B ON)"
RIPWIRE_NO_LOCATOR_AGENT=1 bash "$SKILLS/install.sh" "$TMP/inst" >"$TMP/inst_on.log" 2>&1; rcO=$?
read -r nOn onList < <( listing "$TMP/inst" )
[ "$rcO" -eq 0 ] && [ "$nOn" -eq "$nSkills" ] && [ "$onList" -eq "$listBytes" ] \
    && ok "E: a plain re-run returns every skill to its slim description (${onList} B)" \
    || no "E: the plain re-run left rc=${rcO}, ${nOn} skills, ${onList} B (want ${nSkills} skills, ${listBytes} B)"
RIPWIRE_PREFIX_FULL= RIPWIRE_NO_LOCATOR_AGENT=1 bash "$SKILLS/install.sh" "$TMP/inst_empty" >"$TMP/inst_empty.log" 2>&1; rcE=$?
read -r nEmpty emptyList < <( listing "$TMP/inst_empty" )
[ "$rcE" -eq 0 ] && [ "${nEmpty:-0}" -eq "$nSkills" ] && [ "${emptyList:-0}" -eq "$listBytes" ] \
    && ok "E: RIPWIRE_PREFIX_FULL= (empty) installs the slim descriptions (${emptyList} B), as the wrap block above" \
    || no "E: RIPWIRE_PREFIX_FULL= (empty) left rc=${rcE}, ${nEmpty:-0} skills, ${emptyList:-?} B (want ${nSkills} skills, ${listBytes} B)"
# a payload without the table (a partial checkout, or a package that left it out) must refuse --prefix-full, not install the
# slim descriptions and report success; the destination is not touched (CodeRabbit #911)
STAGE="$TMP/stage/skills"; mkdir -p "$STAGE"; cp "$SKILLS/install.sh" "$STAGE/"; cp -R "$SKILLS/ripwire-router" "$STAGE/"
RIPWIRE_NO_LOCATOR_AGENT=1 bash "$STAGE/install.sh" --prefix-full "$TMP/inst_notable" >"$TMP/inst_notable.log" 2>&1; rcN=$?
[ "$rcN" -eq 2 ] && [ ! -e "$TMP/inst_notable" ] && grep -q 'PREFIX_FULL_DESCRIPTIONS.tsv' "$TMP/inst_notable.log" \
    && ok "E: --prefix-full without PREFIX_FULL_DESCRIPTIONS.tsv refuses (rc 2), names the table, installs nothing" \
    || no "E: --prefix-full without the table: rc=${rcN}, destination $( [ -e "$TMP/inst_notable" ] && echo created || echo absent ): $( tail -n 1 "$TMP/inst_notable.log" )"
RIPWIRE_NO_LOCATOR_AGENT=1 bash "$STAGE/install.sh" "$TMP/inst_notable" >"$TMP/inst_notable_on.log" 2>&1; rcP=$?
[ "$rcP" -eq 0 ] && [ -f "$TMP/inst_notable/ripwire-router/SKILL.md" ] \
    && ok "E: the same payload without --prefix-full still installs (rc 0): the table gates only the OFF arm" \
    || no "E: a plain install from the table-less payload failed: rc=${rcP}: $( tail -n 1 "$TMP/inst_notable_on.log" )"

[ "$fail" -eq 0 ] && echo "prefixbudgetcheck: ALL PASS" || echo "prefixbudgetcheck: FAILURES"
exit "$fail"
