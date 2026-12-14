#!/usr/bin/env bash
# deckcheck.sh — every `--flag` NAMED IN PROSE must actually exist, the generalization of the
# ripwirepubliccheck.sh lesson (match its idiom below) to a different lie: a deck-build agent last
# round fabricated `--doc-drift --dated` — plausible, wrong, and it shipped into a 20-slide deck,
# caught only because an orchestrator happened to grep the built binary's --help text by hand.
# This gate makes that grep automatic and runs it on every prose source that quotes ripwire flags.
#
# Scope (what counts as "prose that quotes flags") — EVERY shipped prose surface in this export:
#   README.md, INSTALL.md, AGENTS.md, CLAUDE.md, CONTRIBUTING.md, CHANGELOG.md — the public-facing and
#                    agent-facing docs at the root; same fabrication risk as a slide.
#   docs/*.md      — ARCHITECTURE / EVALS / METHODOLOGY and the docs index, EXCEPT the generated
#                    docs/COMMANDS.md (see the skip below it).
#   skills/*/SKILL.md and their companion pages (skills/*/*.md) — agent-facing prose written by the
#                    same kind of generation pass, and in THIS tree they already carry real examples
#                    (`--anchor`, `--cochange-boost`) that would have been false positives without the
#                    allowlist below — proof the same fabrication risk lives here, not just in decks.
#   paper/*.md     — the preprint draft and its index. MAXIMAL fabricated-flag risk: a paper is long,
#                    written in one pass, quotes flags in running prose rather than in a command block,
#                    and (unlike a deck) is the surface a reader is least likely to check against
#                    `--help`. It is also the surface where a fabricated flag survives longest, since
#                    a draft is re-read for argument rather than for syntax. Same rule as every other
#                    prose family: every `--flag` it names must exist or be allowlisted with a reason.
#   present/*.js   — THE SHOWCASE DECK GENERATOR, and the surface this gate was written for: the
#                    fabricated `--doc-drift --dated` in the header above shipped into a DECK. The
#                    generator is prose in every way that matters here — flag names typed into slide
#                    strings by hand, re-read for argument rather than for syntax, and rendered into a
#                    binary .pptx/.pdf nobody greps afterwards. The built artifacts are NOT scanned
#                    (same rule as docs/COMMANDS.md: gate the generator, not its output) — and they
#                    cannot be, being binary. Scanning the generator is what makes the deck checkable
#                    at all.
# NOT scanned: docs/captures/*.md is RECORDED OUTPUT, not prose — every flag in it was actually run,
#                    and a capture of a refusal legitimately contains a deliberately-bogus flag.
#              present/*.pptx, present/*.pdf — built artifacts, and binary. Gate the generator.
# HISTORY, and why this list is spelled out rather than globbed loosely: it used to name present/*.py,
# present/*.js, .claude/skills/*/SKILL.md and .agents/skills/*/SKILL.md. None of those paths existed in
# this export WHEN THAT NOTE WAS WRITTEN. Three of the five globs matched nothing, README.md had not
# landed yet, and the gate was quietly scanning ONE directory while its own header described five — the
# green-while-inert shape. addSource() no-ops on a missing file, so a glob that matches nothing is
# silent: keep this list and the tree in agreement by hand, and prefer a path that exists over a glob
# that might.
#   2026-08-10: present/deck5_ripwire_build.js LANDED, and this gate did not notice for as long as it
#   took a human to ask. The path was removed from the scan list as dead and never restored when the
#   file arrived, so the deck — the exact artifact of the fabrication in line 4 — sat unscanned while
#   naming 44 distinct flags. That is the same green-while-inert shape this header warns about, in the
#   opposite direction: not a glob that matches nothing, but a real file no glob covers. The `present`
#   family below is asserted non-empty like every other, so its disappearance fails loudly instead.
#
# SOURCES is deduplicated by RESOLVED path, so a symlinked or repeated file is scanned — and reported
# — once, not twice.
#
# Beyond existence, a flag's VALUE is checked where --help states the permitted set (see "enum values"
# below): `--rank-by=bogus` is as false a claim as `--bogus`, and --help prints those enums verbatim.
#
# A token is allowed if EITHER:
#   (a) it appears in `$BIN --help=all` (the ground truth: what the shipped binary actually parses), or
#   (b) it is listed in test/deckcheck_allowlist.txt with a reason — genuine prose false positives:
#       a REAL ripwire flag --help deliberately omits (RIPWIRE_DEV-gated experiment, deprecated
#       --order alias, a `wrap`-subcommand-only flag), or a flag that belongs to a DIFFERENT tool
#       quoted in a worked example (xmllint --noout, git --raw, cmake --build, aider --read,
#       this repo's own install.sh --hook/--codex/--claude).
# Anything else is a FABRICATION: printed as `file:line: --token` so a human can fix it in one hop.
#
# The allowlist is also checked for ROT: an entry no longer referenced anywhere in the scanned
# sources fails the gate too — an allowlist is not a place old exemptions go to hide forever.
#
# Usage:  bash test/deckcheck.sh   |   RIPWIRE_BIN=asan/ripwire bash test/deckcheck.sh
# Exit codes: 0 = clean. 1 = at least one fabricated/unlisted flag, or a stale allowlist entry.
#             2 = usage error (no binary, no --help output).

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
cd "$ROOT" || { echo "deckcheck: cannot cd to repo root $ROOT"; exit 2; }
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
ALLOWLIST="$ROOT/test/deckcheck_allowlist.txt"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

[ -x "$BIN" ] || { echo "deckcheck: no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
[ -f "$ALLOWLIST" ] || { echo "deckcheck: missing allowlist $ALLOWLIST"; exit 2; }

echo "deckcheck: BIN=$BIN"

# ── the token shape, used identically on --help and on prose ────────────────────────────────────────
# Case-INSENSITIVE first char and `_` allowed, deliberately wider than any real ripwire flag: a
# fabrication must be EXTRACTED before it can be judged. The old shape was anchored to a lowercase
# [a-z] and excluded `_`, so `--Doc-Drift` or `--doc_drift` yielded NO TOKEN AT ALL and a capitalized
# or underscored fabrication sailed through silently — the gate's worst failure mode, since it looks
# like a pass. Every real flag is lowercase-hyphenated, so widening this costs nothing and any
# capitalized/underscored token now lands in front of a human as a FAIL.
TOKEN_RE='--[A-Za-z][A-Za-z0-9_-]*'
# The same shape with a LEFT-CONTEXT GUARD for prose: the char before `--` may not be `-`, `/`, `_` or
# alphanumeric. This kills two false-positive classes that would otherwise pressure someone into
# adding an allowlist row for a flag that was never claimed: a URL path segment (`.../--madeupflag`)
# and a `---foo` typo/em-dash-ish run. `(^|…)` keeps a flag at start-of-line matching.
PROSE_RE='(^|[^-/_A-Za-z0-9])'"$TOKEN_RE"

# ── ground truth: every --flag token the shipped binary's own --help prints ─────────────────────────
"$BIN" --help=all >"$TMP/help.txt" 2>&1
grep -oE -- "$TOKEN_RE" "$TMP/help.txt" | sort -u >"$TMP/valid.txt"
validCount=$( wc -l <"$TMP/valid.txt" | tr -d ' ' )
[ "$validCount" -gt 0 ] || { echo "deckcheck: --help printed zero --flag tokens — broken build or empty help; refusing to run"; exit 2; }

# ── ground truth #2: enum VALUES, harvested from --help itself (no second source of truth) ──────────
# Two harvests, unioned per flag:
#   (A) inline alternations printed next to the flag — `--rank-by=pagerank|authority|hub|rrf|churn`,
#       `--format=xml|columnar`, and `/`-joined mentions elsewhere in the text (`--format=columnar/
#       candidates`). The union matters: `candidates` is a REAL --format value that appears only in
#       the `/` form, so harvesting the `|` list alone would have failed valid prose.
#   (B) flags printed with an uppercase METAVAR (`--order=MODE`), whose values live in the following
#       prose paragraph as `: value (…)` / `| value (…)`.
# A flag is then checked ONLY if this yields >=2 distinct values, i.e. only where --help demonstrably
# enumerates a closed set. That threshold is the safety valve: if --help is ever reformatted so a
# harvest stops matching, the flag silently drops OUT of value-checking (coverage lost, loudly zero
# false positives) rather than fabricating a wrong "permitted set" and failing honest prose.
: >"$TMP/enumpairs.txt"
grep -oE -- "$TOKEN_RE"'=[a-z][a-z0-9.-]*([|/][a-z][a-z0-9.-]*)*' "$TMP/help.txt" \
  | awk -F= '{ flag=$1; n=split($2,v,/[|\/]/); for(i=1;i<=n;i++) if(v[i]!="") print flag"\t"v[i] }' >>"$TMP/enumpairs.txt"
for metaFlag in $( grep -oE -- "$TOKEN_RE"'=[A-Z][A-Z0-9_]*' "$TMP/help.txt" | cut -d= -f1 | sort -u ); do
    awk -v f="$metaFlag" '
        $0 ~ "^ *" f "="        { p = 1 }
        p && /^ *--/ && $0 !~ "^ *" f "=" { p = 0 }
        p                       { printf "%s ", $0 }
    ' "$TMP/help.txt" \
      | grep -oE '[:|] *[a-z][a-z0-9]*(-[a-z0-9]+)* *\(' \
      | tr -d ':|()' | tr -d ' ' \
      | awk -v f="$metaFlag" 'NF { print f"\t"$0 }' >>"$TMP/enumpairs.txt"
done
sort -u "$TMP/enumpairs.txt" >"$TMP/enumvals.txt"
cut -f1 "$TMP/enumvals.txt" | uniq -c | awk '$1 >= 2 { print $2 }' | sort -u >"$TMP/enumflags.all.txt"
# An OPEN set is not an enum: a flag whose --help header lists an UPPERCASE alternative beside its literals
# (`--legend-dict[=core|KEY]`: KEY is any schema key) takes values --help cannot enumerate, so its literals are
# examples, not the permitted set (lane LS1: `--legend-dict=seen` beside `=core` made it look closed).
grep -oE -- "$TOKEN_RE"'\[?=([a-z][a-z0-9.-]*\|)+[A-Z]' "$TMP/help.txt" | sed -E 's/\[?=.*//' | sort -u >"$TMP/openflags.txt"
grep -vxF -f "$TMP/openflags.txt" "$TMP/enumflags.all.txt" >"$TMP/enumflags.txt" || true
enumFlagCount=$( wc -l <"$TMP/enumflags.txt" | tr -d ' ' )

# ── the allowlist: TOKEN<TAB>reason, blank/# lines are comments; every entry must carry a reason ────
awk -F'\t' '!/^[[:space:]]*#/ && NF>=1 && $1!=""' "$ALLOWLIST" >"$TMP/allow_rows.txt"
cut -f1 "$TMP/allow_rows.txt" | sort -u >"$TMP/allow.txt"
while IFS=$'\t' read -r tok reason; do
    [ -z "$tok" ] && continue
    if [ -z "${reason:-}" ]; then
        echo "  BADROW  allowlist entry '$tok' has no reason (TOKEN<TAB>reason required)"
        badAllow=1
    fi
done <"$TMP/allow_rows.txt"

# ── the scanned prose: the root docs, docs/*.md, and the skills tree (see the scope note above) ─────
# addSource dedupes by RESOLVED path (`cd … && pwd -P` follows symlinks, POSIX, no realpath dep) so a
# symlinked duplicate is scanned once, not twice, and a FAIL is reported once.
#
# V3 MED-1: a TOTAL floor alone has zero margin against `rm -rf prompts/` (or any one whole family
# disappearing) if the remaining families happen to sum to exactly the floor, and — worse — it can
# stay silent forever if the other families later grow enough to cover for a vanished one. Each
# addSource call below is tagged with its GLOB FAMILY, and each family is asserted non-empty on its
# own, in addition to the total floor. That is what the total floor below (root docs, docs/*.md,
# skills/*/*.md, prompts/*.md, paper/*.md) always claimed to check; now it actually does.
SOURCES=()
seenKeys=""
rootCount=0; docsCount=0; skillsCount=0; promptsCount=0; paperCount=0; presentCount=0
addSource() {  # addSource <path> <family: root|docs|skills|prompts|paper|present>
    [ -f "$1" ] || return 0
    key="$( cd "$( dirname "$1" )" && pwd -P )/$( basename "$1" )"
    case "$seenKeys" in *"|$key|"*) return 0 ;; esac
    seenKeys="$seenKeys|$key|"
    SOURCES+=( "$1" )
    case "$2" in
        root)    rootCount=$((rootCount + 1)) ;;
        docs)    docsCount=$((docsCount + 1)) ;;
        skills)  skillsCount=$((skillsCount + 1)) ;;
        prompts) promptsCount=$((promptsCount + 1)) ;;
        paper)   paperCount=$((paperCount + 1)) ;;
        present) presentCount=$((presentCount + 1)) ;;
    esac
}
addSource "$ROOT/README.md" root      # arrives with the public-README lane; addSource no-ops until then
addSource "$ROOT/INSTALL.md" root     # install/uninstall steps quote installer and binary flags verbatim
addSource "$ROOT/AGENTS.md" root
addSource "$ROOT/CLAUDE.md" root
addSource "$ROOT/CONTRIBUTING.md" root
addSource "$ROOT/CHANGELOG.md" root
# Unreleased entries live one file per change under changelog.d/ (scripts/changelog_assemble.py folds them into
# CHANGELOG.md at release): the same prose, read before the fold so it is checked while it is still mutable.
for f in "$ROOT"/changelog.d/*.md; do addSource "$f" root; done
for f in "$ROOT"/docs/*.md; do
    # docs/COMMANDS.md is GENERATED from `--help` plus recorded capture samples, and it has a strictly
    # stronger gate of its own: test/docscommandscheck.sh arm (B) proves its documented flag set EQUALS
    # the binary's, in BOTH directions. Scanning it here adds nothing and costs a false positive — its
    # sample blocks are transcripts of commands that were really run, INCLUDING the deliberate refusal
    # demos (`--format=bogus`, `--rank-by=bogus`), which the value arm below cannot tell from a claim.
    # Same rule the old header stated for built artifacts: gate the generator, not its output.
    case "$f" in */COMMANDS.md) continue ;; esac
    addSource "$f" docs
done
for f in "$ROOT"/skills/*/SKILL.md;         do addSource "$f" skills; done
for f in "$ROOT"/skills/*/*.md;             do addSource "$f" skills; done
for f in "$ROOT"/skills/*/*/SKILL.md;       do addSource "$f" skills; done
for f in "$ROOT"/prompts/*.md;              do addSource "$f" prompts; done
for f in "$ROOT"/paper/*.md;                do addSource "$f" paper;   done
for f in "$ROOT"/present/*.js;              do addSource "$f" present; done

# A scan of nothing is not a pass. The old refusal threshold was a single TOTAL count, which one
# surviving family could satisfy while another vanished entirely — the failure that let this gate go
# inert (mutation-proven: `rm -rf prompts/` left the total at exactly the old floor, still a PASS).
# Each glob family must contribute at least one source, independent of what the others total.
[ "$rootCount"    -ge 1 ] || { echo "deckcheck: 0 root-doc prose source(s) found (README.md/INSTALL.md/AGENTS.md/CLAUDE.md/CONTRIBUTING.md/CHANGELOG.md) — refusing to run"; exit 2; }
[ "$docsCount"    -ge 1 ] || { echo "deckcheck: 0 docs/*.md prose source(s) found — refusing to run"; exit 2; }
[ "$skillsCount"  -ge 1 ] || { echo "deckcheck: 0 skills/*/*.md prose source(s) found — refusing to run"; exit 2; }
[ "$promptsCount" -ge 1 ] || { echo "deckcheck: 0 prompts/*.md prose source(s) found — refusing to run"; exit 2; }
[ "$paperCount"   -ge 1 ] || { echo "deckcheck: 0 paper/*.md prose source(s) found — refusing to run"; exit 2; }
[ "$presentCount" -ge 1 ] || { echo "deckcheck: 0 present/*.js deck-generator source(s) found — refusing to run"; exit 2; }
[ "${#SOURCES[@]}" -ge 40 ] || {
    echo "deckcheck: only ${#SOURCES[@]} prose source(s) found — expected >=40 (root docs, docs/*.md, skills/*/*.md, prompts/*.md, paper/*.md, present/*.js)."
    printf '        found: %s\n' "${SOURCES[@]#$ROOT/}"
    echo "        A near-empty scan reads as a PASS while checking nothing; refusing to run."
    exit 2; }

fail=0
badValueCount=0
: >"$TMP/used_tokens.txt"
for f in "${SOURCES[@]}"; do
    rel="${f#$ROOT/}"
    # (1) flag EXISTENCE. sed strips the left-context guard char the PROSE_RE captured.
    while IFS=: read -r lineNo tok; do
        [ -z "$tok" ] && continue
        tok="--${tok#*--}"          # drop the left-context guard char PROSE_RE captured
        printf '%s\n' "$tok" >>"$TMP/used_tokens.txt"
        if grep -qxF -- "$tok" "$TMP/valid.txt"; then
            continue   # (a) real, documented flag
        fi
        if grep -qxF -- "$tok" "$TMP/allow.txt"; then
            continue   # (b) explained false positive
        fi
        printf '  FAIL  %s:%s: %s — not in `%s --help`, not in %s\n' "$rel" "$lineNo" "$tok" "$(basename "$BIN")" "$(basename "$ALLOWLIST")"
        fail=1
    done < <( grep -noE -- "$PROSE_RE" "$f" )

    # (2) flag VALUE, for the flags --help enumerates a closed set for. Only bare lowercase literals
    #     are judged; a placeholder (--top-k=N, --cache=PATH, --lego=I) is never a claim about a value.
    while IFS=: read -r lineNo pair; do
        [ -z "$pair" ] && continue
        pair="--${pair#*--}"
        pFlag="${pair%%=*}"; pVal="${pair#*=}"
        [ -z "$pVal" ] && continue
        grep -qxF -- "$pFlag" "$TMP/enumflags.txt" || continue
        grep -qxF -- "$( printf '%s\t%s' "$pFlag" "$pVal" )" "$TMP/enumvals.txt" && continue
        printf '  FAIL  %s:%s: %s=%s — %s is not a value `%s --help` lists for %s (permitted: %s)\n' \
            "$rel" "$lineNo" "$pFlag" "$pVal" "$pVal" "$(basename "$BIN")" "$pFlag" \
            "$( awk -F'\t' -v f="$pFlag" '$1==f{ printf "%s%s", sep, $2; sep="|" }' "$TMP/enumvals.txt" )"
        badValueCount=$((badValueCount + 1))
        fail=1
    done < <( grep -noE -- "$PROSE_RE"'=[a-z][a-z0-9.-]*' "$f" )
done

# ── allowlist rot: every entry must still be referenced by at least one scanned source ──────────────
sort -u "$TMP/used_tokens.txt" >"$TMP/used_unique.txt"
staleCount=0
while IFS= read -r tok; do
    [ -z "$tok" ] && continue
    grep -qxF -- "$tok" "$TMP/used_unique.txt" && continue
    echo "  FAIL  allowlist entry '$tok' is unused — no scanned source mentions it anymore (stale exemption, remove it)"
    staleCount=$((staleCount + 1))
    fail=1
done <"$TMP/allow.txt"

usedCount=$( wc -l <"$TMP/used_unique.txt" | tr -d ' ' )
echo "deckcheck: scanned ${#SOURCES[@]} file(s), ${usedCount} distinct --flag token(s), ${validCount} known-valid (--help), $( wc -l <"$TMP/allow.txt" | tr -d ' ' ) allowlisted, ${staleCount} stale-allowlist, ${enumFlagCount} value-checked enum flag(s), ${badValueCount} bad value(s)"

# ── §P9 "amp= definition": --help must define amp= numerically and distinguish it from --impact's
# reaches=, not just print the bare token — a stray-flag scan (the rest of this gate) can't catch a
# documented-but-undefined attribute, so this is a narrow, separate content assertion.
HELPTXT="$( "$BIN" --help=all 2>&1 )"
printf '%s' "$HELPTXT" | grep -q 'amp = |direct callers|' \
    && ok_amp=1 || ok_amp=0
printf '%s' "$HELPTXT" | grep -q 'NOT the same quantity as --impact'"'"'s reaches=' \
    && ok_ampvsreaches=1 || ok_ampvsreaches=0
if [ "$ok_amp" = 1 ] && [ "$ok_ampvsreaches" = 1 ]; then
    echo "  PASS  --help defines amp= numerically and distinguishes it from --impact's reaches="
else
    echo "  FAIL  --help is missing the amp= numeric definition and/or its contrast with reaches= (amp_defined=$ok_amp vs_reaches=$ok_ampvsreaches)"
    fail=1
fi

# ── §P10 CHANGELOG HEADING INTEGRITY (added 2026-09-23, lane/ack-backfill-followups incident) ──────
# A CHANGELOG edit that added an `## [Unreleased]` section REPLACED the `## [0.6.2] — 2026-09-21`
# heading outright instead of inserting above it — ~2,870 lines of shipped 0.6.2 release notes silently
# read as unreleased, and nothing in the gate suite caught it: the flag-fabrication scan above only
# reads CHANGELOG.md's PROSE, never its heading STRUCTURE. A narrow, separate content assertion, same
# shape as §P9 above: every `## [...]` release heading committed on origin/main must still be present
# here, in the same relative order (a new heading may be ADDED anywhere, including above the pinned
# ones, but none of the pinned ones may be dropped, reordered, or renamed), and at most one
# `## [Unreleased]` heading may exist, sitting above every real release heading, never below one.
if MAINCHANGELOG="$( git -C "$ROOT" show origin/main:CHANGELOG.md 2>/dev/null )" && [ -n "$MAINCHANGELOG" ]; then
    printf '%s' "$MAINCHANGELOG" >"$TMP/changelog_main.md"
    if python3 - "$ROOT/CHANGELOG.md" "$TMP/changelog_main.md" <<'PYEOF'
import re, sys
localPath, mainPath = sys.argv[1], sys.argv[2]
pat = re.compile(r'^(## \[.*)$', re.M)
local = pat.findall(open(localPath, encoding='utf-8').read())
main  = pat.findall(open(mainPath, encoding='utf-8').read())
mainReleases = [h for h in main if '[Unreleased]' not in h]

# The newest release heading on origin/main may still be untagged, and its date then moves to the day
# it is tagged: that one heading is pinned by its version (`## [0.7.2]`) and its date may change.
# Every older heading is pinned byte for byte, so a dropped, reordered or renamed release still fails.
verPat = re.compile(r'^## \[[^\]]*\]')
def pinKey(h, newest):
    m = verPat.match(h)
    return m.group(0) if newest and m else h
newestMain = mainReleases[0] if mainReleases else None
mainKeys = [pinKey(h, h == newestMain) for h in mainReleases]
localKeys = [pinKey(h, newestMain is not None and pinKey(h, True) == pinKey(newestMain, True)) for h in local]

ok = True
missing = [h for h, k in zip(mainReleases, mainKeys) if k not in localKeys]
for h in missing:
    print("  FAIL  CHANGELOG heading missing (present on origin/main): %s" % h)
    ok = False

# subsequence order: each pinned heading, in turn, must be found no earlier than the previous one.
idx = 0
for h, k in zip(mainReleases, mainKeys):
    if h in missing:
        continue
    found = localKeys.index(k, idx) if k in localKeys[idx:] else -1
    if found == -1:
        print("  FAIL  CHANGELOG heading out of order: %s" % h)
        ok = False
        continue
    idx = found + 1

unreleased = [h for h in local if '[Unreleased]' in h]
if len(unreleased) > 1:
    print("  FAIL  CHANGELOG carries %d [Unreleased] headings — at most one is allowed" % len(unreleased))
    ok = False
# Against EVERY local release heading, not only origin/main's first: a release heading this branch adds
# above the pinned ones is a release too, and [Unreleased] below it would file notes under the wrong one.
localReleases = [h for h in local if '[Unreleased]' not in h]
if unreleased and localReleases:
    if local.index(unreleased[0]) > local.index(localReleases[0]):
        print("  FAIL  CHANGELOG's [Unreleased] heading sits BELOW a release heading (%s) — it must sit above every release" % localReleases[0])
        ok = False

if ok:
    print("  PASS  CHANGELOG heading integrity — every origin/main release heading is present, in order, and at most one [Unreleased] sits above them")
sys.exit(0 if ok else 1)
PYEOF
    then
        :
    else
        fail=1
    fi
else
    echo "  SKIP  CHANGELOG heading integrity — origin/main not in this checkout (shallow clone or foreign repo)"
fi

if [ "${badAllow:-0}" = "1" ]; then
    echo "deckcheck: FAIL — malformed allowlist row(s) above"
    exit 1
fi
if [ "$fail" -ne 0 ]; then
    echo "deckcheck: FAILURES ABOVE"
    exit 1
fi
echo "deckcheck: ALL PASS — every --flag named in scanned prose is real (documented or allowlisted)"
exit 0
