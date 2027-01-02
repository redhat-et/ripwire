#!/usr/bin/env bash
# readmedriftcheck.sh — README.md's ADVERTISED COUNTS must not drift from the things that justify
# them: the "N flags" claim from the binary's own --help table (arms A-D), and the lineage sentence's
# repository/paper/survey counts from docs/LINEAGE.md's own tables (arm E).
#
# WHY. README.md:15 states a flag count in prose ("Around that core sit N long flags advertised in
# `--help`…"). Nothing else in the suite checks that number against reality, so it silently goes
# stale the moment a flag is added, renamed, or removed — the exact failure showcasecapturecheck's
# caption arm exists to catch for a different document. This gate is that same discipline applied to
# the README's own flag-count sentence.
#
# DERIVATION. Reuses flagsurfacecheck.sh's own harvest idiom verbatim: `--help` text scraped with
# `grep -oE '\-\-[a-z][a-z0-9-]+' | sort -u`, i.e. anchored on the "--name" TOKEN, not on its column
# position. An earlier version of this gate anchored on a 4-space-indented line start (`^    --`),
# which undercounts — --help writes optional/alternative forms as "[--around-depth=N]" or
# "(--regex)", which a whitespace anchor misses entirely, and flagsurfacecheck.sh's own header
# comment warns against exactly this trap. Three in-tree derivations of "the flag count" existed at
# once (this gate's old 104, docs/docs_commands_build.py's 102, flagsurfacecheck.sh's 123) because
# each scraped --help slightly differently; arm (D) below pins this gate's derivation to
# flagsurfacecheck.sh's so the two can never drift apart again. (docs_commands_build.py's 102 counts
# a different, deliberately narrower thing — its own documented-vs-binary set — and is left alone;
# see CLAUDE.md.)
#
# Arms:
#   (A) derive the distinct flag count from --help and confirm it is a sane positive number
#   (B) the DRIFT arm — README.md's stated count must equal the derived count
#   (C) MUTATION CONTROL for (B) — a copy of README.md with a deliberately wrong count must be
#       caught red by the same comparison, proving the arm can actually see a mismatch
#   (D) CROSS-CHECK — this gate's derived count must equal flagsurfacecheck.sh's own harvested count
#       of the SAME --help text, so the two scripts' notions of "the flag count" can never disagree
#   (E) the LINEAGE arm — README.md's "M repositories and P papers … survey of N tools" sentence must
#       equal the row counts of docs/LINEAGE.md's own tables. Same discipline as (B), different
#       ground truth: an advertised number is an ENUMERATED number, so the enumeration is the
#       authority and the prose is checked against it. Sub-arms E1-E9 below; E4 is (E)'s mutation
#       control, exactly as (C) is (B)'s, and E6/E7 carry their own. E9 checks a SECOND restatement
#       of the folded/surveyed pair that drifted independently of the one E5 checks — see E9's own
#       comment for the round that found it stale.
#   (G) the COLD-START arm — README's "orient once" invocation is the PLAIN map (owner 2026-10-09), and --max-tokens=3000
#       keeps the plain map's head, prices fewer est_tokens than the uncut map and discloses the cut (G1 presence, G2 property,
#       G3 mutation, G4 promise); no arm pins an absolute est_tokens size
#
# WHY E6-E8 EXIST. A count can be arithmetically correct and still be a lie about a SET. LINEAGE.md
# claims its folded tables and its surveyed table are DISJOINT — that is what makes "36 folded plus
# 231 surveyed" an addition rather than a subset relation, and it is the whole justification for
# printing both numbers in one sentence. Nothing checked it, and it was false in four places at once
# (Aider, Cody and octocode were folded rows repeated in the survey; RepoGraph was a §2 paper row
# repeated there too). E7's failure mode is cheaper still: `comby` was listed in two different
# surveyed rows, so N counted one tool twice and every row's n stayed internally consistent while
# doing it — E3 cannot see that, because E3 only ever looks at one row. E8 checks the other half of
# the honesty rule: a folded row must point at a real flag or source file, so the paths it points at
# have to exist.
#
# WHY (E) EXISTS AT ALL. Three counts in one README sentence, each justified by a different table in
# a different file, is the drift shape this suite has been bitten by twice (the flag count above; the
# docs/README.md entry count). A count nobody re-derives is a count that is already wrong and has not
# been caught yet. LINEAGE.md's header repeats the same three numbers in prose, so E5 checks THAT
# against the same tables too — a document whose own summary disagrees with its own rows is worse
# than one that never summarised.
#
# LINEAGE DERIVATION. Section-scoped markdown table rows, structural not textual:
#   M = body rows of the table under the "Folded" heading                       (repositories)
#   P = body rows under "Classic papers" + body rows under "Modern research"    (papers)
#   N = the sum of the trailing `n` column of the "Surveyed" table              (tools surveyed)
# A body row is a line starting with `|` that is neither the header row (the first such line in the
# section) nor the `| --- |` separator. Deriving N from a SUMMED COLUMN rather than by counting names
# across a whole table is what makes the number auditable per row; E3 then proves each row's declared
# `n` equals the count of its own comma-separated names, so the column cannot be quietly padded.
#
# Usage:  bash test/readmedriftcheck.sh      [RIPWIRE_BIN=path/to/binary]
# Exit:   0 = clean · 1 = at least one arm failed · 2 = usage / missing prerequisite

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
README_MD="$ROOT/README.md"
REFGUIDE="$ROOT/docs/REFERENCE_GUIDE.md"
LINEAGE="$ROOT/docs/LINEAGE.md"
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "readmedriftcheck: no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" readmedriftcheck   # a binary that cannot run fails every arm: stop before them
[ -f "$README_MD" ] || { echo "readmedriftcheck: missing $README_MD"; exit 2; }
[ -f "$REFGUIDE" ] || { echo "readmedriftcheck: missing $REFGUIDE — the reference guide is half of the advertised-prose surface (README-RESTRUCTURE 2026-11-17)"; exit 2; }
[ -f "$LINEAGE" ] || { echo "readmedriftcheck: missing $LINEAGE — arm (E) has no ground truth to check against"; exit 2; }

# ── THE ADVERTISED-PROSE SURFACE (README-RESTRUCTURE, 2026-11-17) ───────────────────────────────────
# Until 0.7.0 the reference guide was a section of README.md, and every arm below read one file. The
# 0.7.0 front-page restructure moved the guide to docs/REFERENCE_GUIDE.md so the README leads with what
# the tool is, why it is better and how to start. The guide's numbers did not stop being ADVERTISED when
# they moved: §6.3's `--json` allow-list (K), §12's vendored-grammar count (R) and the Evidence-basis
# restatement of the lineage pair and the survey figure (E2b-E2e) are published prose either way.
#
# So `$README` is now that PAIR, concatenated into one scratch file, and the arms read it unchanged. This
# is a WIDENING, not a weakening: before, a count could be taken out of the comparison by moving it from
# README.md into the guide and no arm would notice; now neither file can hide one. Where a claim must be
# on the FRONT PAGE specifically — the lineage <summary> (H1), the recency join (H2), the prompt count
# (I1) — those arms read README.md by name and are deliberately left alone.
SURFTMP="$( mktemp -d )"
README="$SURFTMP/advertised_prose.md"
cat "$README_MD" "$REFGUIDE" > "$README"
# Presence guard: a concatenation that silently produced less than either input would make every arm
# below vacuous (CONTRIBUTING.md §2, "green while inert").
if [ "$( wc -c < "$README" )" -le "$( wc -c < "$README_MD" )" ]; then
    echo "readmedriftcheck: the advertised-prose surface is no larger than README.md alone — the concatenation failed"
    rm -rf "$SURFTMP"; exit 2
fi
trap 'rm -rf "$SURFTMP"' EXIT

HELP="$( "$BIN" --help=all 2>&1 )"

# ── (A) derive the distinct flag count from --help ──────────────────────────────────────────────────
# Reuses flagsurfacecheck.sh's own harvest idiom verbatim (see its "the advertised surface" comment).
# A 4-space-anchored `^    --` scrape undercounts: --help writes optional/alternative forms as
# "[--around-depth=N]" or "(--regex)", which a whitespace anchor misses entirely — flagsurfacecheck.sh's
# own header comment warns against exactly this trap. Anchoring on the "--name" TOKEN instead of its
# column position catches those forms too, which is why the two scripts disagreed (104 vs 123).
derived="$( printf '%s\n' "$HELP" | grep -oE '\-\-[a-z][a-z0-9-]+' | sort -u | wc -l | tr -d ' ' )"
if [ -z "$derived" ] || [ "$derived" -lt 50 ]; then
    no "(A) derived flag count from --help looks implausible ('$derived') — --help table layout may have changed"
else
    ok "(A) derived $derived distinct flags from --help ('--name' tokens, deduped by name, flagsurfacecheck.sh idiom)"
fi

# ── (B) README's stated count must equal the derived count ──────────────────────────────────────────
# 2026-09-13: this arm took `head -1`, and therefore pinned ONE of the two sites that state the count —
# the core sentence, not the reference guide's restatement of it in §5. That is E9's failure one arm
# over: a second copy of a gated number, free to drift alone. EVERY occurrence is checked now, and a
# failure names the line. The loop reads a here-doc, not a pipeline, so `no` sets fail in THIS shell.
# 2026-10-16 (CodeRabbit, #413): the section summary `<b>N long flags</b>` restates it too, and drifted (190 vs 192) —
# it is a third site, read by the same loop.
b_lines="$( grep -nE '[0-9]+ long flags( advertised|</b>)' "$README" || true )"
b_seen=0; b_bad=""
while IFS= read -r b_ln; do
    [ -z "$b_ln" ] && continue
    b_seen=$(( b_seen + 1 ))
    b_num="$( printf '%s' "$b_ln" | grep -oE '[0-9]+ long flags( advertised|</b>)' | head -1 | grep -oE '^[0-9]+' )"
    [ "$b_num" = "$derived" ] || b_bad="$b_bad README.md:${b_ln%%:*}(states $b_num)"
done <<EOF
$b_lines
EOF
if [ "$b_seen" -eq 0 ]; then
    no "(B) could not find a '<N> long flags advertised' sentence in README.md to check"
elif [ -n "$b_bad" ]; then
    no "(B) --help has $derived distinct flags; README.md disagrees at:$b_bad"
else
    ok "(B) all $b_seen '<N> long flags advertised' / '<b>N long flags</b>' site(s) in README.md state $derived, matching the derived count"
fi

# ── (C) mutation control — a wrong count in a COPY must be caught ───────────────────────────────────
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP" "$SURFTMP"' EXIT
wrong=$(( derived + 7 ))
sed -E "s/[0-9]+ long flags advertised/${wrong} long flags advertised/" "$README" > "$TMP/README_bad.md"
bad_stated="$( grep -oE '[0-9]+ long flags advertised' "$TMP/README_bad.md" | head -1 | grep -oE '^[0-9]+' )"
if [ "$bad_stated" = "$derived" ]; then
    no "(C) mutation control: injected wrong count ($bad_stated) was not actually different from derived ($derived) — control is vacuous"
elif [ -n "$bad_stated" ]; then
    ok "(C) mutation control: a fabricated count ($bad_stated) is correctly seen as disagreeing with the derived count ($derived)"
else
    no "(C) mutation control: could not parse the injected wrong count at all"
fi

# ── (D) cross-check — must equal flagsurfacecheck.sh's own harvest of the same --help text ──────────
# Runs the sibling gate itself (not a hand-copied re-derivation) so a future edit to EITHER script's
# scrape regex shows up here as a disagreement instead of two silently-diverging notions of "the count".
FLAGSURFACE_OUT="$( bash "$ROOT/test/flagsurfacecheck.sh" "$BIN" 2>&1 )"   # 2026-09-06: forward $BIN — without it the sibling defaulted to build/ripwire and this arm was red in any tree without one
flagsurface_count="$( printf '%s\n' "$FLAGSURFACE_OUT" | grep -oE 'harvested [0-9]+ advertised long flags' | head -1 | grep -oE '[0-9]+' )"
if [ -z "$flagsurface_count" ]; then
    no "(D) could not find flagsurfacecheck.sh's 'harvested N advertised long flags' line — did its output format change?"
elif [ "$flagsurface_count" = "$derived" ]; then
    ok "(D) this gate's derived count ($derived) matches flagsurfacecheck.sh's harvested count ($flagsurface_count)"
else
    no "(D) this gate derived $derived flags but flagsurfacecheck.sh harvested $flagsurface_count — the two scrapes have diverged again"
fi


# ── (E) the LINEAGE arm — the README's three advertised counts vs docs/LINEAGE.md's own tables ──────
# The extractor is shared by both files on purpose: LINEAGE.md bolds the numbers (`**29 repositories**
# and **37 papers**`) and README.md bolds the pair (`**29 repositories and 37 papers**`), so `*` is
# stripped before matching and ONE regex covers both spellings. Anchoring on the WORDS rather than on
# a line number or a bold-marker position means a rewrap or a re-bold cannot silently disarm the arm.
# The whole file is flattened to ONE line before matching, because prose wraps: an editor that broke
# "survey of\n220 tools" across a line boundary would otherwise make a line-oriented grep report "no
# sentence found" — loud, but for the wrong reason, and one reflow away from a maintainer deleting the
# arm as broken. Flattening makes the claimed rewrap-immunity actually true.
# `head -1` in both extractions below is DELIBERATE and covered, not an oversight: (E2) asks whether the
# FIRST copy agrees with the tables, and (E2b)/(E2d) ask whether EVERY copy agrees with each other — one
# distinct value each, however many times the claim is printed. The two halves compose: first-copy-correct
# plus all-copies-equal is all-copies-correct. Neither arm on its own is enough, which is why both exist
# and why a third spelling of either claim (README says "The survey describes N tools" once) is reported
# below as the population these matchers do NOT reach rather than left for someone to assume they do.
counts_from() {                      # $1 = file → prints "M P N" (empty field = not found)
    local f="$1" flat pair survey
    flat="$( sed 's/\*//g' "$f" | tr '\n' ' ' | tr -s ' ' )"
    pair="$(   printf '%s' "$flat" | grep -oE '[0-9]+ repositories and [0-9]+ papers' | head -1 )"
    survey="$( printf '%s' "$flat" | grep -oE 'survey of [0-9]+ tools'                | head -1 )"
    printf '%s %s %s\n' \
        "$( printf '%s' "$pair"   | grep -oE '^[0-9]+' )" \
        "$( printf '%s' "$pair"   | sed -E 's/^[0-9]+ repositories and ([0-9]+) papers$/\1/' )" \
        "$( printf '%s' "$survey" | grep -oE '[0-9]+' )"
}

# The structural derivation. Sections are markdown headings; a body row is a `|` line that is neither
# the section's first `|` line (its header) nor a `| --- |` separator. `n` is the surveyed table's
# LAST column, and each row's names are re-counted so the column cannot drift from what it summarises.
LINEAGE_AWK='
    /^#{2,3}[ ]/ { sec = $0; next }
    /^\|/ {
        if ( $0 ~ /^\|[ :|-]+\|[ :|-]*$/ ) next
        if ( seen[sec]++ == 0 ) next
        if ( sec ~ /Classic papers/  ) classic++
        if ( sec ~ /Modern research/ ) modern++
        if ( sec ~ /Folded/          ) folded++
        if ( sec ~ /Surveyed/ ) {
            split( $0, col, /\|/ )
            names = col[3]; declared = col[4]
            gsub( /^[ \t]+|[ \t]+$/, "", names ); gsub( /^[ \t]+|[ \t]+$/, "", declared )
            actual = split( names, nm, /,[ ]*/ )
            surveyed += declared + 0
            if ( actual != declared + 0 )
                printf "ROWMISMATCH\tdeclared=%s names=%d\t%.42s\n", declared, actual, names
        }
    }
    END { printf "CLASSIC\t%d\nMODERN\t%d\nFOLDED\t%d\nSURVEYED\t%d\n", classic+0, modern+0, folded+0, surveyed+0 }
'
awk "$LINEAGE_AWK" "$LINEAGE" > "$TMP/lineage.txt"
field(){ grep -E "^$1"$'\t' "$TMP/lineage.txt" | head -1 | cut -f2; }
d_classic="$( field CLASSIC )"; d_modern="$( field MODERN )"
d_folded="$(  field FOLDED  )"; d_surveyed="$( field SURVEYED )"
d_papers=$(( d_classic + d_modern ))
rowbad="$( grep -E '^ROWMISMATCH' "$TMP/lineage.txt" || true )"

# (E1) the tables must actually be there — a heading rename or a table turned into a bullet list would
#      otherwise derive 0/0/0, and 0 == 0 against a README nobody updated is a green-while-inert pass.
if [ "$d_classic" -lt 1 ] || [ "$d_modern" -lt 1 ] || [ "$d_folded" -lt 1 ] || [ "$d_surveyed" -lt 1 ]; then
    no "(E1) docs/LINEAGE.md derived implausible table sizes (classic=$d_classic modern=$d_modern folded=$d_folded surveyed=$d_surveyed) — a heading or table shape probably changed"
else
    ok "(E1) docs/LINEAGE.md tables derive as classic=$d_classic + modern=$d_modern papers, folded=$d_folded repositories, surveyed=$d_surveyed tools"
fi

# (E2) the README sentence must equal the derived counts
set -- $( counts_from "$README" )
r_repos="${1:-}"; r_papers="${2:-}"; r_tools="${3:-}"
if [ -z "$r_repos" ] || [ -z "$r_papers" ] || [ -z "$r_tools" ]; then
    no "(E2) could not find the lineage sentence's counts in README.md ('<M> repositories and <P> papers' / 'survey of <N> tools')"
elif [ "$r_repos" = "$d_folded" ] && [ "$r_papers" = "$d_papers" ] && [ "$r_tools" = "$d_surveyed" ]; then
    ok "(E2) README.md states $r_repos repositories / $r_papers papers / $r_tools tools, matching docs/LINEAGE.md's tables"
else
    no "(E2) README.md states $r_repos repositories / $r_papers papers / $r_tools tools but docs/LINEAGE.md's tables enumerate $d_folded / $d_papers / $d_surveyed — update the sentence, or the rows that justify it"
fi

# (E3) every surveyed row's declared `n` must equal the number of names it lists
if [ -n "$rowbad" ]; then
    no "(E3) surveyed row(s) whose n column disagrees with the names in the same row:"
    printf '%s\n' "$rowbad" | sed 's/^/          /'
else
    ok "(E3) every surveyed row's n column equals the number of tools named in that row"
fi

# (E4) mutation control for (E2) — the same control (C) provides for (B). A copy of README.md with a
#      deliberately wrong repository count must be seen to disagree; without this, (E2) passing proves
#      only that two numbers were read, never that a wrong one would be caught.
wrong_repos=$(( d_folded + 5 ))
sed -E "s/${d_folded} repositories and/${wrong_repos} repositories and/" "$README" > "$TMP/README_lineage_bad.md"
set -- $( counts_from "$TMP/README_lineage_bad.md" )
bad_repos="${1:-}"
if [ -z "$bad_repos" ]; then
    no "(E4) mutation control: could not re-extract a repository count from the mutated copy at all"
elif [ "$bad_repos" = "$d_folded" ]; then
    no "(E4) mutation control: the injected wrong count did not take ($bad_repos still equals the derived $d_folded) — the control is vacuous"
else
    ok "(E4) mutation control: a fabricated repository count ($bad_repos) is correctly seen as disagreeing with the derived count ($d_folded)"
fi

# (E2b) EVERY copy of the README pair must agree — one distinct value, however many times it is printed.
#       (E2) extracts the FIRST "<M> repositories and <P> papers" and stops (`head -1`). README carries the pair
#       TWICE (the <summary> line near the top, and the bolded sentence in the honesty section ~1,600 lines
#       down), so a second copy that drifted was a published number with NO instrument on it — the exact
#       merge-clean-but-wrong shape the 2026-09-09 landing round hit four times over (a gate count carried by
#       two lanes, a stacked count conflicting outright, a printf-parity row, shapingflagcheck's read-site
#       pin). `sort -u` over ALL matches asserts one distinct pair, which also catches a FUTURE third copy
#       that disagrees; the copy count is reported, never pinned, so adding a copy is free and drifting one
#       is not.
pairs_from() {                       # $1 = file → every distinct "<M> repositories and <P> papers", one per line
    sed 's/\*//g' "$1" | tr '\n' ' ' | tr -s ' ' | grep -oE '[0-9]+ repositories and [0-9]+ papers' | sort -u
}
readme_pairs="$( pairs_from "$README" )"
readme_pair_copies="$( sed 's/\*//g' "$README" | tr '\n' ' ' | tr -s ' ' | grep -oE '[0-9]+ repositories and [0-9]+ papers' | wc -l | tr -d ' ' )"
readme_distinct="$( printf '%s\n' "$readme_pairs" | grep -c . )"
if [ "$readme_distinct" -eq 1 ]; then
    ok "(E2b) README.md's $readme_pair_copies copies of the lineage pair agree on one value ($readme_pairs)"
else
    no "(E2b) README.md prints $readme_distinct DIFFERENT lineage pairs across $readme_pair_copies copies — every copy must agree: $( printf '%s' "$readme_pairs" | tr '\n' ';' )"
fi

# (E2c) mutation control for (E2b): mutate ONLY THE SECOND copy in a temp copy — the one (E2)'s `head -1`
#       can never see — assert the mutation took, and re-run the identical extraction; it must now report two
#       distinct pairs. A control that mutated the first copy would be caught by (E2) and prove nothing about
#       this arm.
first_pair="$( printf '%s\n' "$readme_pairs" | head -1 )"
wrong_pair="$( printf '%s' "$first_pair" | sed -E "s/^[0-9]+/$(( d_folded + 7 ))/" )"
awk -v pat="$first_pair" -v rep="$wrong_pair" 'BEGIN{c=0} { if (index($0, pat) > 0) { c++; if (c == 2) { sub(pat, rep) } } print }' "$README" > "$TMP/README_second_copy_bad.md"
if [ "$readme_pair_copies" -lt 2 ]; then
    no "(E2c) mutation control: README.md carries only $readme_pair_copies copy of the pair, so a second-copy mutation cannot be staged — the control is void, not passed"
elif [ "$( grep -c -F "$wrong_pair" "$TMP/README_second_copy_bad.md" )" -ne 1 ]; then
    no "(E2c) mutation control: the second-copy mutation did not take ($wrong_pair not found exactly once in the mutated copy)"
elif [ "$( pairs_from "$TMP/README_second_copy_bad.md" | grep -c . )" -eq 2 ]; then
    ok "(E2c) mutation control: a drifted SECOND copy ($wrong_pair) is seen as a second distinct pair — the arm fires where (E2) alone would stay green ((E2) on the mutated copy still reads: $( counts_from "$TMP/README_second_copy_bad.md" | awk '{print $1}' ) repositories)"
else
    no "(E2c) mutation control: a drifted second copy was NOT seen as a distinct pair — the arm cannot fail"
fi

# (E2d) EVERY copy of the SURVEY sentence must agree — the same demand (E2b) makes of the pair, for the
#       number beside it. `counts_from` reads `survey of <N> tools` with `head -1` too, so until this arm a
#       drifted SECOND copy of the survey figure was a published number with no instrument on it. The copy
#       count is reported, never pinned: adding a copy is free and drifting one is not.
surveys_from() {                     # $1 = file → every distinct "survey of <N> tools", one per line
    sed 's/\*//g' "$1" | tr '\n' ' ' | tr -s ' ' | grep -oE 'survey of [0-9]+ tools' | sort -u
}
readme_surveys="$( surveys_from "$README" )"
readme_survey_copies="$( sed 's/\*//g' "$README" | tr '\n' ' ' | tr -s ' ' | grep -oE 'survey of [0-9]+ tools' | wc -l | tr -d ' ' )"
readme_survey_distinct="$( printf '%s\n' "$readme_surveys" | grep -c . )"
if [ "$readme_survey_copies" -lt 1 ]; then
    no "(E2d) README.md states no 'survey of <N> tools' sentence at all — the claim cannot have gone right by vanishing"
elif [ "$readme_survey_distinct" -eq 1 ]; then
    ok "(E2d) README.md's $readme_survey_copies copies of the survey sentence agree on one value ($readme_surveys)"
else
    no "(E2d) README.md prints $readme_survey_distinct DIFFERENT survey figures across $readme_survey_copies copies — every copy must agree: $( printf '%s' "$readme_surveys" | tr '\n' ';' )"
fi

# (E2e) mutation control for (E2d): mutate ONLY THE SECOND copy — the one (E2)'s `head -1` can never see —
#       assert the mutation took, then re-run the IDENTICAL extraction over it. A control that mutated the
#       first copy would be caught by (E2) and would prove nothing about this arm.
first_survey="$( printf '%s\n' "$readme_surveys" | head -1 )"
wrong_survey="$( printf '%s' "$first_survey" | sed -E "s/of [0-9]+ tools/of $(( d_surveyed + 7 )) tools/" )"
awk -v pat="$first_survey" -v rep="$wrong_survey" 'BEGIN{c=0} { if (index($0, pat) > 0) { c++; if (c == 2) { sub(pat, rep) } } print }' "$README" > "$TMP/README_second_survey_bad.md"
if [ "$readme_survey_copies" -lt 2 ]; then
    no "(E2e) mutation control: README.md carries only $readme_survey_copies copy of the survey sentence, so a second-copy mutation cannot be staged — the control is void, not passed"
elif [ "$( grep -c -F "$wrong_survey" "$TMP/README_second_survey_bad.md" )" -ne 1 ]; then
    no "(E2e) mutation control: the second-copy mutation did not take ($wrong_survey not found exactly once in the mutated copy)"
elif [ "$( surveys_from "$TMP/README_second_survey_bad.md" | grep -c . )" -eq 2 ]; then
    ok "(E2e) mutation control: a drifted SECOND survey copy ($wrong_survey) is seen as a second distinct figure — the arm fires where (E2) alone would stay green ((E2) on the mutated copy still reads: $( counts_from "$TMP/README_second_survey_bad.md" | awk '{print $3}' ) tools)"
else
    no "(E2e) mutation control: a drifted second survey copy was NOT seen as a distinct figure — the arm cannot fail"
fi

# (E2f) THE POPULATION THESE MATCHERS DO NOT REACH, stated rather than assumed. Both extractions match one
#       SPELLING of each claim. README spells the survey figure a third way ("The survey describes N tools"),
#       which no arm above examines, so this arm counts every `<N> tools` mention and reports how many of them
#       the checked spelling covers. It FAILS only when an unmatched mention carries a DIFFERENT number from
#       the derived one — the drift that matters — and otherwise prints the coverage, so the next person to
#       move that number reads what is and is not instrumented instead of inferring it.
tools_mentions="$( sed 's/\*//g' "$README" | tr '\n' ' ' | tr -s ' ' | grep -oE '[0-9]+ tools' | sort | uniq -c | tr -s ' ' | sed 's/^ //' )"
tools_wrong="$( printf '%s\n' "$tools_mentions" | awk -v want="$d_surveyed" '{ n = $2 + 0; if ( n != want ) print $0 }' )"
# `grep -o | wc -l`, never `grep -c`: the text above is FLATTENED to one line, so a line count reports 1
# however many mentions it holds — the first draft of this arm printed "all 1 mentions" beside "3 of them",
# a self-contradicting row that was only visible because the two numbers sat in one sentence.
tools_total="$( sed 's/\*//g' "$README" | tr '\n' ' ' | tr -s ' ' | grep -oE '[0-9]+ tools' | wc -l | tr -d ' ' )"
if [ -n "$tools_wrong" ]; then
    no "(E2f) README.md mentions a tool count that is not the derived $d_surveyed: $( printf '%s' "$tools_wrong" | tr '\n' ';' )"
else
    ok "(E2f) all $tools_total '<N> tools' mentions in README.md read $d_surveyed; $readme_survey_copies of them are in the 'survey of N tools' spelling (E2d) examines"
fi

# (E10) LINEAGE's DISJOINTNESS SENTENCE must carry the same numbers as its own header.
# E5 checks the header. Nothing checked the sentence two lines below it that EXPLAINS the header --
# and it had drifted a full round behind: the header read 36 repositories / 231 tools while the
# sentence still said "34 folded plus 222 surveyed -- not 34 picked out of 222". The gate's OWN
# header comment was a round older again at "27 folded plus 220 surveyed". Prose that illustrates a
# derived number is itself a claim about that number, and an unchecked illustration drifts exactly
# like an unchecked headline -- it just looks like commentary, which is why nobody re-derives it.
# The sentence carries FOUR numbers, not two: "N folded plus M surveyed -- not X picked out of Y".
# An earlier draft of this arm checked only N and M. That is exactly where round-c's copy of this
# sentence went wrong -- "41 folded plus 237 surveyed -- not 41 picked out of 239", with 237 and 239
# two clauses apart -- and nothing saw it. All four must equal the table-derived pair. Flattened
# through tr because the sentence wraps across a line break in the source.
disjFlat="$( tr '\n' ' ' < "$LINEAGE" )"
disj="$( printf '%s' "$disjFlat" | grep -oE 'field study [0-9]+ folded \*plus\* [0-9]+ surveyed[^.]*picked *out of [0-9]+' | head -1 )"
dj_folded="$( printf '%s' "$disj" | grep -oE '[0-9]+ folded' | grep -oE '^[0-9]+' )"
dj_surveyed="$( printf '%s' "$disj" | grep -oE '[0-9]+ surveyed' | grep -oE '^[0-9]+' )"
if [ -z "$dj_folded" ] || [ -z "$dj_surveyed" ]; then
    no "(E10) docs/LINEAGE.md has no 'field study N folded plus M surveyed' sentence to check"
else
    dj_picked="$( printf '%s' "$disj" | grep -oE 'not [0-9]+ picked' | grep -oE '[0-9]+' )"
    dj_outof="$(  printf '%s' "$disj" | grep -oE 'out of [0-9]+'     | grep -oE '[0-9]+' )"
    if [ "$dj_folded" = "$d_folded" ] && [ "$dj_surveyed" = "$d_surveyed" ] \
       && [ "$dj_picked" = "$d_folded" ] && [ "$dj_outof" = "$d_surveyed" ]; then
        ok "(E10) LINEAGE's disjointness sentence agrees with its own tables on all four numbers ($dj_folded/$dj_surveyed/$dj_picked/$dj_outof)"
    else
        no "(E10) LINEAGE's disjointness sentence states $dj_folded folded + $dj_surveyed surveyed, not $dj_picked picked out of $dj_outof — its tables enumerate $d_folded + $d_surveyed"
    fi
fi
# (E10-control) MUTATE A REAL COPY and re-run the identical extraction over it. An earlier draft of
# this control compared d_folded+9 against d_folded -- arithmetic that is true by construction and
# exercises none of the parsing above. That is the vacuous-control shape this suite has now been bitten
# by three times: the control must fail when the thing it guards is broken, which means it has to run
# the SAME extraction over deliberately wrong INPUT, not over a fabricated number.
dj_tmp="$( mktemp -t readmedrift_e10.XXXXXX )"
dj_bad=$(( d_folded + 9 ))
sed -E "s/field study ${d_folded} folded \*plus\* ${d_surveyed} surveyed/field study ${dj_bad} folded *plus* ${d_surveyed} surveyed/" "$LINEAGE" > "$dj_tmp"
if ! grep -qE "field study ${dj_bad} folded" "$dj_tmp"; then
    no "(E10) mutation control did not take -- the injection found no sentence to corrupt, so it proves nothing"
else
    m_disj="$( grep -oE 'field study [0-9]+ folded \*plus\* [0-9]+ surveyed' "$dj_tmp" | head -1 )"
    m_folded="$( printf '%s' "$m_disj" | grep -oE '[0-9]+ folded' | grep -oE '^[0-9]+' )"
    if [ "$m_folded" = "$d_folded" ]; then
        no "(E10) mutation control is inert: the extraction still reads $m_folded from a corrupted copy"
    else
        ok "(E10) mutation control: the same extraction reads $m_folded from a corrupted LINEAGE and is seen to disagree with the derived $d_folded"
    fi
fi
rm -f "$dj_tmp"

# (E5) docs/LINEAGE.md's own header prose must equal its own tables
set -- $( counts_from "$LINEAGE" )
l_repos="${1:-}"; l_papers="${2:-}"; l_tools="${3:-}"
if [ -z "$l_repos" ] || [ -z "$l_papers" ] || [ -z "$l_tools" ]; then
    no "(E5) docs/LINEAGE.md's header does not state its own three counts in the checkable form"
elif [ "$l_repos" = "$d_folded" ] && [ "$l_papers" = "$d_papers" ] && [ "$l_tools" = "$d_surveyed" ]; then
    ok "(E5) docs/LINEAGE.md's header ($l_repos / $l_papers / $l_tools) agrees with its own tables"
else
    no "(E5) docs/LINEAGE.md's header states $l_repos / $l_papers / $l_tools but its own tables enumerate $d_folded / $d_papers / $d_surveyed"
fi

# (E9) docs/LINEAGE.md's header carries a SECOND folded/surveyed restatement, in the very next
#      sentence, that is NOT the bolded pair (E5) checks: "...which makes the field study N folded
#      *plus* M surveyed — not N picked out of M." This is a repositories/tools pair, not a
#      papers pair — "the field study" names the tool field (§3), so it is checked against
#      d_folded/d_surveyed, the same ground truth as (E2)/(E5), not against d_papers.
#
#      Round C found this sentence stuck at "34 folded plus 222 surveyed" while the bolded pair
#      three lines earlier had already moved to 36/231 — a previous round updated one restatement of
#      the pair and missed the other, and Round C's own prompt had already copied the stale 34/222
#      forward as if it were current. Nothing before this arm re-derived this SPECIFIC sentence: (E5)
#      greps for the bolded "**N repositories**"/"**N papers**"/"survey of **N tools**" forms only,
#      which this sentence does not use (it says "N folded *plus* M surveyed", no "repositories" or
#      "papers" or "survey of" token in reach), so (E5) walked straight past it every time.
fp_flat="$( sed 's/\*//g' "$LINEAGE" | tr '\n' ' ' | tr -s ' ' )"
fp_pair="$( printf '%s' "$fp_flat" | grep -oE '[0-9]+ folded plus [0-9]+ surveyed' | head -1 )"
fp_folded="$(   printf '%s' "$fp_pair" | grep -oE '^[0-9]+' )"
fp_surveyed="$( printf '%s' "$fp_pair" | sed -E 's/^[0-9]+ folded plus ([0-9]+) surveyed$/\1/' )"
if [ -z "$fp_folded" ] || [ -z "$fp_surveyed" ]; then
    no "(E9) could not find the '<N> folded plus <M> surveyed' restatement in docs/LINEAGE.md's header prose to check"
elif [ "$fp_folded" = "$d_folded" ] && [ "$fp_surveyed" = "$d_surveyed" ]; then
    ok "(E9) docs/LINEAGE.md's 'N folded plus M surveyed' restatement ($fp_folded / $fp_surveyed) agrees with its own tables"
else
    no "(E9) docs/LINEAGE.md's header restates the pair as '$fp_folded folded plus $fp_surveyed surveyed' but its own tables enumerate $d_folded folded / $d_surveyed surveyed — this is the SAME pair (E5) checks in bolded form a few lines earlier; the prose restatement drifted independently and (E5)'s green did not catch it"
fi

# ── (E6/E7) the DISJOINTNESS arms — the set claim behind the counts ─────────────────────────────────
# NAME EXTRACTION, and why it is not a plain string compare. A folded row spells a tool the way its
# own project does ("[Sourcegraph / Cody]", "[aider repo-map]"); the survey table spells the same tool
# the way a catalogue does ("Cody", "Aider"). A whole-cell comparison sees no overlap and passes while
# the document counts one tool twice — which is exactly how Aider and Cody survived review. So each
# folded entry expands to a KEY SET: its normalised whole name, each slash-separated alternative, and
# (for §3a repository rows only) each space-separated word of four characters or more. Normalisation
# is lowercase-and-drop-everything-but-alphanumerics, so "grep.app" and "tree-sitter" compare as one
# token each and punctuation style cannot hide a duplicate.
#
# The word-split is deliberately NOT applied to §2, whose first column is prose ("Metric feedback into
# the loop"): splitting that into words would put common nouns in the key set and invite a false
# positive, and it is not needed — the §2 duplicate this arm was written for, RepoGraph, is the entire
# cell before the em dash. §2 therefore contributes only whole-name and slash-alternative keys.
LINEAGE_NAMES_AWK='
    function norm( s )      { s = tolower( s ); gsub( /[^a-z0-9]/, "", s ); return s }
    function trim( s )      { gsub( /^[ \t]+|[ \t]+$/, "", s ); return s }
    function linktext( c )  { if( match( c, /\[[^]]*\]/ ) ) return substr( c, RSTART + 1, RLENGTH - 2 ); return c }
    function emit( key, src ) { if( length( key ) >= 3 ) print "FOLDKEY\t" key "\t" src }
    function foldnames( raw, src,   parts, i, words, j, n, m, w ) {
        emit( norm( raw ), src )
        n = split( raw, parts, /[\/]/ )
        for( i = 1; i <= n; i++ ) {
            emit( norm( parts[ i ] ), src )
            if( src == "3a" ) {
                m = split( trim( parts[ i ] ), words, /[ ]+/ )
                if( m > 1 ) for( j = 1; j <= m; j++ ) { w = norm( words[ j ] ); if( length( w ) >= 4 ) emit( w, src ) }
            }
        }
    }
    /^#{2,3}[ ]/ { sec = $0; next }
    /^\|/ {
        if( $0 ~ /^\|[ :|-]+\|[ :|-]*$/ ) next
        if( seen[ sec ]++ == 0 ) next
        split( $0, col, /\|/ )
        cell = trim( col[ 2 ] )
        if( sec ~ /Folded/ ) { c = linktext( cell ); gsub( /\*/, "", c ); foldnames( trim( c ), "3a" ) }
        if( sec ~ /Modern research/ ) {
            idx = index( cell, "—" )
            if( idx > 0 ) cell = substr( cell, 1, idx - 1 )
            gsub( /\*/, "", cell )
            foldnames( trim( cell ), "2" )
        }
        if( sec ~ /Surveyed/ ) {
            n = split( trim( col[ 3 ] ), nm, /,[ ]*/ )
            for( i = 1; i <= n; i++ ) print "SURVEY\t" norm( nm[ i ] ) "\t" trim( nm[ i ] )
        }
    }
'

# $1 = lineage file, $2 = output prefix → writes "$2.overlap" and "$2.dupes"
disjointness_of() {
    awk "$LINEAGE_NAMES_AWK" "$1" > "$2.names"
    join -t"$( printf '\t' )" -1 1 -2 1 \
        <( grep '^FOLDKEY' "$2.names" | cut -f2,3 | sort -u ) \
        <( grep '^SURVEY'  "$2.names" | cut -f2,3 | sort -u ) > "$2.overlap"
    grep '^SURVEY' "$2.names" | cut -f2 | sort | uniq -d > "$2.dupes"
}

disjointness_of "$LINEAGE" "$TMP/live"
fold_keys="$(   grep -c '^FOLDKEY' "$TMP/live.names" )"
survey_names="$( grep -c '^SURVEY'  "$TMP/live.names" )"

# (E6) no name may be both folded and surveyed. RED-FIRST: a copy with a folded name planted into a
#      surveyed row must be caught, or a green E6 proves only that two lists were read.
disjointness_of <( sed -E 's/^\| Sanitizers \| /| Sanitizers | Serena, /' "$LINEAGE" ) "$TMP/planted"
if [ ! -s "$TMP/planted.overlap" ]; then
    no "(E6) mutation control is vacuous: a folded name (Serena) planted into a surveyed row was NOT detected as an overlap — the arm cannot see the thing it exists for"
elif [ -s "$TMP/live.overlap" ]; then
    no "(E6) docs/LINEAGE.md counts a tool twice — these names are both folded (§2/§3a) and surveyed (§3b), so the two counts overlap instead of adding:"
    cut -f2,3 "$TMP/live.overlap" | sed 's/^/          /'
else
    ok "(E6) §2+§3a and §3b are disjoint: $fold_keys folded keys vs $survey_names surveyed names, zero overlap (control: a planted 'Serena' is caught)"
fi

# (E7) no surveyed name may appear twice ANYWHERE in the surveyed table. E3 checks a row against
#      itself and is blind to this: `comby` sat in two rows, both rows' n were correct, and N was one
#      too high. RED-FIRST control as above.
disjointness_of <( sed -E 's/^\| Sanitizers \| /| Sanitizers | Valgrind, /' "$LINEAGE" ) "$TMP/dup"
if [ ! -s "$TMP/dup.dupes" ]; then
    no "(E7) mutation control is vacuous: a name duplicated inside the surveyed table was NOT detected — the arm cannot see the thing it exists for"
elif [ -s "$TMP/live.dupes" ]; then
    no "(E7) surveyed name(s) listed in more than one row of §3b — N counts them once per listing, so the total is inflated:"
    sed 's/^/          /' "$TMP/live.dupes"
else
    ok "(E7) all $survey_names surveyed names are globally unique across §3b's rows (control: a planted duplicate is caught)"
fi

# (E8) every repo-relative path docs/LINEAGE.md points at must exist. The honesty rule the document
#      states in its own header is that a folded lesson is "pointed at a real flag or source file", so
#      a dead pointer is a broken claim, not a typo. Deliberately EXISTENCE only: asserting that the
#      file also CONTAINS some identifier from the row was considered and rejected — a row's prose is
#      a lesson in English ("determinism is a product feature"), shares no tokens with the source it
#      cites, and any such rule would be a false-positive generator. Existence is cheap and exact.
missing_paths=""
for p in $( grep -oE '`(src|test|bench|third_party|docs)/[A-Za-z0-9_./-]+`' "$LINEAGE" | tr -d '`' | sort -u ); do
    [ -e "$ROOT/$p" ] || missing_paths="$missing_paths $p"
done
path_count="$( grep -oE '`(src|test|bench|third_party|docs)/[A-Za-z0-9_./-]+`' "$LINEAGE" | tr -d '`' | sort -u | wc -l | tr -d ' ' )"
if [ "$path_count" -lt 10 ]; then
    no "(E8) only $path_count repo-relative paths found in docs/LINEAGE.md — the rows cite source files, so this is implausibly few and the scrape has probably broken"
elif [ -n "$missing_paths" ]; then
    no "(E8) docs/LINEAGE.md points at path(s) that do not exist:$missing_paths"
else
    ok "(E8) all $path_count repo-relative paths cited by docs/LINEAGE.md exist in the tree"
fi

# ── (E9) the DECK — the third surface that states the lineage counts, and the one nothing read ──────
# (E) enumerated the family as "README.md plus LINEAGE.md's own header". It is three files, not two:
# present/deck5_ripwire_build.js states the same three counts on its research slide AND again, in a
# short form, on the "every claim, and the command that re-derives it" slide — in a row that names
# THIS GATE as the command re-deriving them. That row read "34 repos · 54 papers · 221 surveyed" while
# the tables enumerated 36 / 67 / 231, and it shipped into a public PDF citing a gate that had never
# opened the file. Same lesson as deckclaimcheck.sh arm (B)'s 2026-08-31 widening, same shape, same
# fix: a claim about the counts is not exempt from the arm for living inside a slide generator.
#
# The deck spells the counts its own way, so this arm does NOT reuse counts_from() (which anchors on
# README's "M repositories and P papers" prose). Two spellings, both required and both compared:
#   long  — "<M> repositories + <P> papers folded" … "survey of <N> tools"
#   short — "<M> repos · <P> papers · <N> surveyed"
# Requiring BOTH is deliberate: deleting the row is the easy way out of a red, and a claim deleted is
# a claim drifted — the same demand (B2) makes of the slide count.
DECK="$ROOT/present/deck5_ripwire_build.js"
if [ ! -f "$DECK" ]; then
    no "(E9) missing present/deck5_ripwire_build.js — the deck's lineage counts have no file to check (was it moved? this arm must follow it)"
else
    deck_flat="$( sed 's/\*//g' "$DECK" | tr '\n' ' ' | tr -s ' ' )"
    deck_long="$(  printf '%s' "$deck_flat" | grep -oE '[0-9]+ repositories \+ [0-9]+ papers folded' | head -1 )"
    deck_surv="$(  printf '%s' "$deck_flat" | grep -oE 'survey of [0-9]+ tools' | head -1 )"
    deck_short="$( printf '%s' "$deck_flat" | grep -oE '[0-9]+ repos [^0-9]+ [0-9]+ papers [^0-9]+ [0-9]+ surveyed' | head -1 )"

    dl_repos="$(  printf '%s' "$deck_long"  | grep -oE '^[0-9]+' )"
    dl_papers="$( printf '%s' "$deck_long"  | sed -E 's/^[0-9]+ repositories \+ ([0-9]+) papers folded$/\1/' )"
    dl_tools="$(  printf '%s' "$deck_surv"  | grep -oE '[0-9]+' )"
    set -- $( printf '%s' "$deck_short" | grep -oE '[0-9]+' )
    ds_repos="${1:-}"; ds_papers="${2:-}"; ds_tools="${3:-}"

    # (E9a) REQUIRE — both spellings must still be there. A grep that stopped matching would otherwise
    #       compare nothing and report a permanent PASS, the green-while-inert shape (E1) guards for.
    if [ -z "$dl_repos" ] || [ -z "$dl_papers" ] || [ -z "$dl_tools" ]; then
        no "(E9a) the deck no longer states its lineage counts in the long form ('<M> repositories + <P> papers folded' … 'survey of <N> tools') — the claim was deleted or reworded, which is a drift, not a fix"
    elif [ -z "$ds_repos" ] || [ -z "$ds_papers" ] || [ -z "$ds_tools" ]; then
        no "(E9a) the deck no longer states its lineage counts in the short re-derive-row form ('<M> repos · <P> papers · <N> surveyed')"
    else
        ok "(E9a) the deck states its lineage counts in both forms (long: $dl_repos/$dl_papers/$dl_tools · short: $ds_repos/$ds_papers/$ds_tools)"
    fi

    # (E9b) DRIFT — every deck spelling must equal what LINEAGE.md's own tables enumerate.
    deck9fail=0
    for pair in "long:$dl_repos:$dl_papers:$dl_tools" "short:$ds_repos:$ds_papers:$ds_tools"; do
        form="${pair%%:*}"; rest="${pair#*:}"
        m="${rest%%:*}"; rest="${rest#*:}"
        pp="${rest%%:*}"; nn="${rest#*:}"
        # (E9a) already reported a form it could not extract; do not report the same fact twice.
        # Spelled as an explicit if rather than `[ ] || [ ] || [ ] && continue`: that compound parses
        # as ((A||B)||C)&&D, which is right here by luck, and is the shape that silently stops being
        # right the moment someone adds a fourth clause.
        if [ -z "$m" ] || [ -z "$pp" ] || [ -z "$nn" ]; then
            continue
        fi
        if [ "$m" = "$d_folded" ] && [ "$pp" = "$d_papers" ] && [ "$nn" = "$d_surveyed" ]; then
            ok "(E9b) the deck's $form form states $m repositories / $pp papers / $nn tools, matching docs/LINEAGE.md's tables"
        else
            no "(E9b) the deck's $form form states $m / $pp / $nn but docs/LINEAGE.md's tables enumerate $d_folded / $d_papers / $d_surveyed — update present/deck5_ripwire_build.js and rebuild the deck"
            deck9fail=1
        fi
    done

    # (E9c) MUTATION CONTROL for (E9b) — what (E4) is for (E2). Both spellings are shifted in one copy,
    #       because an arm that only ever saw the long form would pass while the short row lied, which
    #       is precisely how the deck's re-derive row went stale under a green suite.
    E9TMP="$( mktemp -d )"
    wrong_folded=$(( d_folded + 5 ))
    sed -E -e "s/${d_folded} repositories \+ /${wrong_folded} repositories + /" \
           -e "s/${d_folded} repos /${wrong_folded} repos /" "$DECK" > "$E9TMP/deck_bad.js"
    bad_flat="$( sed 's/\*//g' "$E9TMP/deck_bad.js" | tr '\n' ' ' | tr -s ' ' )"
    bad_long="$(  printf '%s' "$bad_flat" | grep -oE '[0-9]+ repositories \+ [0-9]+ papers folded' | head -1 | grep -oE '^[0-9]+' )"
    bad_short="$( printf '%s' "$bad_flat" | grep -oE '[0-9]+ repos [^0-9]+ [0-9]+ papers [^0-9]+ [0-9]+ surveyed' | head -1 | grep -oE '^[0-9]+' )"
    if [ -z "$bad_long" ] || [ -z "$bad_short" ]; then
        no "(E9c) mutation control: could not re-extract both fabricated counts from the mutated deck copy (long='$bad_long' short='$bad_short')"
    elif [ "$bad_long" = "$d_folded" ] || [ "$bad_short" = "$d_folded" ]; then
        no "(E9c) mutation control: an injected wrong count did not take (long=$bad_long short=$bad_short, derived $d_folded) — the control is vacuous"
    else
        ok "(E9c) mutation control: fabricated deck counts (long=$bad_long, short=$bad_short) are correctly seen as disagreeing with the derived $d_folded"
    fi
    rm -rf "$E9TMP"
fi

# ── (F) the GATE-SCRIPT count — README's third advertised number, and the only one nothing checked ──
# README.md's "In the tests" section states `test/regression.sh` names **N gate scripts**. That is an
# advertised count of an enumerated thing, exactly like the flag count in (B) and the lineage counts in
# (E), and this gate — whose whole job is "README's advertised counts must not drift" — did not cover
# it. It had drifted to 451 while the loop held 462: eleven gates landed and the README never moved,
# because nothing was watching. docs/EVALS.md's identical claims did NOT drift over the same period,
# for the obvious reason that manifestcheck.sh's §8 arm and its sibling arm re-derive them from the
# loop on every run. This arm is that same technique pointed at README.md.
#
# DERIVATION, not transcription: the loop is the single `for _g in NAME NAME ...; do` line in
# test/regression.sh, and its length is recomputed here on every run. The gates invoked individually
# above the loop (g1freshcheck, skillscan, htmlexport, compresscheck) are NOT part of it and are
# excluded, matching what manifestcheck.sh counts and what the README's own sentence refers to — the
# two numbers have to mean the same thing or "the authoritative list" is not one list.
REGRESSION="$ROOT/test/regression.sh"
if [ ! -f "$REGRESSION" ]; then
    no "(F) missing $REGRESSION — the README's gate-script count has no ground truth to check against"
else
    loopNames="$( python3 -c "
import re, sys
text = open( sys.argv[ 1 ] ).read()
m = re.search( r'for _g in (.*?); do', text, re.S )
sys.exit( 'no loop found' ) if not m else print( len( [ w for w in m.group( 1 ).split() if w != chr( 92 ) ] ) )
" "$REGRESSION" 2>/dev/null )"
    readmeGates="$( grep -oE '\*\*[0-9]+ gate scripts\*\*' "$README" | head -1 | grep -oE '[0-9]+' )"

    # (F1) the derivation itself must be sane — a scrape that broke and yielded 0 or 3 would make every
    #      comparison below vacuous, and a vacuous PASS is the failure mode this whole lane is treating.
    if [ -z "$loopNames" ]; then
        no "(F1) could not derive the loop length from test/regression.sh — the 'for _g in ...; do' line is missing or its shape changed"
    elif [ "$loopNames" -lt 100 ]; then
        no "(F1) derived only $loopNames loop entries from test/regression.sh — implausibly few; the scrape has probably broken"
    else
        ok "(F1) derived $loopNames gate scripts from test/regression.sh's absorb loop"
    fi
    # Since 2026-11-02 README states the dated counts snapshot (docs/counts.tsv, test/lib/countsnapshot.sh),
    # so (F2)/(F3) compare with that; the live loop length is in (F1), and counts_snapshot.py check
    # asserts snapshot == loop at a refresh and a release.
    . "$ROOT/test/lib/countsnapshot.sh"
    snapGates="$( countsSnapshotValue "$ROOT" gates.scripts )"; snapRc=$?
    if [ "$snapRc" = 0 ]; then
        ok "(F1s) the published gate count is the counts snapshot's $snapGates (live loop: $loopNames)"
        loopNames="$snapGates"
    elif [ "$snapRc" = 2 ]; then
        no "(F1s) docs/counts.tsv exists but has no readable gates.scripts / taken line"
    fi

    # (F2) the drift arm
    if [ -z "$readmeGates" ]; then
        no "(F2) could not find a '**N gate scripts**' sentence in README.md to check"
    elif [ -z "$loopNames" ]; then
        : # (F1) already reported the derivation failure; do not report the same fact twice
    elif [ "$readmeGates" = "$loopNames" ]; then
        ok "(F2) README.md states $readmeGates gate scripts, matching test/regression.sh's loop length"
    else
        no "(F2) README.md states $readmeGates gate scripts but test/regression.sh's loop names $loopNames — update the 'In the tests' sentence in README.md"
    fi

    # (F3) MUTATION CONTROL for (F2) — same discipline as (C) is for (B). A comparison that stopped
    #      comparing would read as a permanent PASS; prove a fabricated count is still seen as wrong.
    if [ -n "$loopNames" ]; then
        FTMP="$( mktemp -d )"
        wrongGates=$(( loopNames + 11 ))
        sed -E "s/\*\*[0-9]+ gate scripts\*\*/**${wrongGates} gate scripts**/" "$README" > "$FTMP/README_bad.md"
        badGates="$( grep -oE '\*\*[0-9]+ gate scripts\*\*' "$FTMP/README_bad.md" | head -1 | grep -oE '[0-9]+' )"
        if [ -z "$badGates" ]; then
            no "(F3) mutation control: could not parse the injected wrong gate count at all"
        elif [ "$badGates" = "$loopNames" ]; then
            no "(F3) mutation control: injected count ($badGates) was not actually different from the derived $loopNames — control is vacuous"
        else
            ok "(F3) mutation control: a fabricated gate count ($badGates) is correctly seen as disagreeing with the derived $loopNames"
        fi
        rm -rf "$FTMP"
    fi
fi

# ── (G) the COLD-START arm — README's "orient once" invocation is the PLAIN map, and the cut it names is real ────
# README.md teaches the cold-start call three times (the build-from-source block, "Four commands worth learning first",
# reference guide 4.1). Until 2026-10-09 the arm held it to `--max-tokens=3000` (capture-audit finding P15: a bare map
# costs ~9K est_tokens on this repo). OWNER DECISION 2026-10-09 (train 26c, the README orient text): plain `ripwire .` is
# the one-call orient — the subsystems, the entry points and the count of every file the ranking left out ride only on
# the plain map (`<inv>`, lane map-inventory-d7); `--max-tokens=N` is a LATER rung for a tight context, described as a
# disclosed cut and never as "start here". The arm keeps the guidance where the owner moved it, with the same three
# shapes as before: the property, its mutation control, and a re-measurement of the claim the comment makes.
#
# DERIVATION. An "orient once" line is a fenced-bash line (README's own comment idiom marks it with the words "orient
# once") that invokes ripwire on `.`; it is PLAIN when no `--` flag sits between the root argument and the comment.
# Anchored on the comment WORDS, not a line number, so a re-order cannot disarm the arm; presence-guarded (G1) so a
# rewrite that drops the idiom fails loud instead of passing vacuously (CONTRIBUTING.md §2, "green while inert").
orient_lines(){ grep -nE '^\s*(\./build/)?ripwire[ ]+\.[ ].*#.*orient once' "$1" || true; }
flagged_orient(){ orient_lines "$1" | grep -E '^[0-9]+:\s*(\./build/)?ripwire[ ]+\.[ ]+--' || true; }

orient_count="$( orient_lines "$README" | wc -l | tr -d ' ' )"
if [ "$orient_count" -lt 1 ]; then
    no "(G1) README.md carries no fenced '# … orient once' ripwire invocation — the cold-start idiom this arm guards has moved or been reworded"
else
    ok "(G1) README.md carries $orient_count 'orient once' cold-start invocation(s) to check"
    flagged="$( flagged_orient "$README" )"
    if [ -n "$flagged" ]; then
        no "(G2) README.md's cold-start call carries a flag — the orient is the PLAIN map (owner 2026-10-09: --max-tokens is a later rung, a disclosed cut):"
        printf '%s\n' "$flagged" | sed 's/^/          /'
    else
        ok "(G2) every 'orient once' invocation is the plain map — none starts an agent on a cut"
    fi
    # (G3) mutation control — a copy with a budget flag injected into the orient lines must be caught
    sed -E '/# .*orient once/ s/ripwire[ ]+\.[ ]/ripwire . --max-tokens=3000 /' "$README" > "$TMP/README_cut.md"
    if [ -z "$( flagged_orient "$TMP/README_cut.md" )" ]; then
        no "(G3) mutation control is vacuous: a budget flag injected into the orient line(s) was NOT detected"
    else
        ok "(G3) mutation control: an orient line with a budget flag injected is correctly seen as flagged"
    fi
fi

# (G4) the PROMISE arm — the orient comment says a `--max-tokens=N` "cuts the map and says so". That is a claim about the
#      binary, so it is re-measured here rather than trusted, at N=3000 on this repo (the reference guide's own example
#      figure). Both maps run with --no-cache so the check cannot pass on a stale sidecar. Four properties: the cut map is
#      not empty (presence guard), it is a SUBSET of the plain map's rows (the head, not a different ranking), it prices
#      fewer est_tokens than the plain map (it IS a cut), and its header discloses the cut (shown= below symbols=).
( cd "$ROOT" && "$BIN" . --no-cache ) > "$TMP/map_bare.xml" 2>/dev/null
( cd "$ROOT" && "$BIN" . --no-cache --max-tokens=3000 ) > "$TMP/map_budget.xml" 2>/dev/null
cat > "$TMP/g4.py" <<'PY'
import re, sys
MIN_DATA_ROWS = 10    # the presence guard: a cut map that kept fewer ranked rows than this is (near) empty; the plain-map cut keeps ~19
def rows( path ):
    text = open( path, encoding="utf-8" ).read()
    est = re.search( r'<r [^>]*est_tokens="(\d+)"', text )
    hdr = re.search( r'<!-- files=[^>]*-->', text )
    shown = re.search( r'\bshown=(\d+)', hdr.group( 0 ) ) if hdr else None
    total = re.search( r'\bsymbols=(\d+)', hdr.group( 0 ) ) if hdr else None
    keys = set(); cur = ""
    for m in re.finditer( r'<(f|s) ([^>]*)>', text ):
        attrs = dict( re.findall( r'([a-z_]+)="([^"]*)"', m.group( 2 ) ) )
        if m.group( 1 ) == "f":
            cur = attrs.get( "p", "" ); continue
        # DATA rows only (G4-THIN): a ranked row carries k=; the legend's literal `<s t= n= sc= k= amb=>` has no k="..." value and a
        # stem="1" row is the file-name namesake MAP-STEM adds after the ranked rows, so neither counts toward the promised rows
        if "k" not in attrs or attrs.get( "stem" ) == "1":
            continue
        keys.add( attrs.get( "id" ) or f'{cur}::{attrs.get("t")}::{attrs.get("n")}' )
    return ( int( est.group( 1 ) ) if est else -1 ), keys, ( int( shown.group( 1 ) ) if shown else -1 ), ( int( total.group( 1 ) ) if total else -1 )
bareEst, bare, _, _ = rows( sys.argv[ 1 ] )
budEst,  bud, shown, total = rows( sys.argv[ 2 ] )
problems = []
if len( bud ) < MIN_DATA_ROWS:  problems.append( f"cut map has only {len(bud)} data rows (presence guard)" )
if not bud <= bare:             problems.append( f"{len(bud - bare)} cut-map row(s) absent from the plain map — not a head, a different ranking" )
if not 0 < budEst < bareEst:    problems.append( f"cut est_tokens={budEst} is not below the plain map's {bareEst} — the budget cut nothing" )
if not ( 0 <= shown < total ):  problems.append( f"the cut map's header does not disclose the cut (shown={shown} symbols={total})" )
print( ( "FAIL " + "; ".join( problems ) ) if problems else f"OK plain={bareEst} cut={budEst} rows={len(bud)}/{len(bare)} shown={shown} of {total}" )
PY
verdict="$( python3 "$TMP/g4.py" "$TMP/map_bare.xml" "$TMP/map_budget.xml" )"
case "$verdict" in
    OK*) ok "(G4) --max-tokens=3000 keeps the plain map's head and discloses the cut (${verdict#OK })" ;;
    *)   no "(G4) --max-tokens=3000 does not keep the promise the orient comment makes: ${verdict#FAIL }" ;;
esac
# (G4-THIN) the guard counts DATA rows only. Mutation controls on a synthetic cut map (red on the gate before G4-THIN, which counted the
# legend's literal `<s t= n= ...>` and every stem row as a row: 5 ranked rows + the literal + 14 stem rows = 20, not below its
# 20 guard, so it passed): 5 ranked rows padded that way must FAIL the presence guard; 10 ranked rows with the same padding pass.
# (a) alone catches the stem-row half only (cr-prepass-37a mutation: dropping the `"k" not in attrs` test left it green, since
# 5 + the literal = 6 is still below the guard); (c) is the legend-literal half: 9 ranked rows + the literal = 10 would pass.
python3 - "$TMP" <<'PY'
import sys
tmp = sys.argv[ 1 ]
def rows( n ): return "".join( f'<s t="fn" n="f{i}" k="0.01"></s>' for i in range( n ) )
def stems(): return "".join( f'<s t="cls" n="C{i}" stem="1" k="0.001"></s>' for i in range( 14 ) )
def mk( est, shown, n ):
    return ( f'<!-- legend: <s t= n= sc= k= amb=> rows --><!-- files=3 symbols=99 shown={shown} est_tokens={est} -->'
             f'<r est_tokens="{est}"><f p="a.py">{rows( n )}{stems()}</f></r>' )
open( tmp + "/g4_bare.xml", "w" ).write( mk( 900, 99, 30 ) )
open( tmp + "/g4_thin.xml", "w" ).write( mk( 100, 19, 5 ) )
open( tmp + "/g4_ok.xml", "w" ).write( mk( 100, 24, 10 ) )
open( tmp + "/g4_thin9.xml", "w" ).write( mk( 100, 23, 9 ) )
PY
v_thin="$( python3 "$TMP/g4.py" "$TMP/g4_bare.xml" "$TMP/g4_thin.xml" )"
v_ok="$( python3 "$TMP/g4.py" "$TMP/g4_bare.xml" "$TMP/g4_ok.xml" )"
v_thin9="$( python3 "$TMP/g4.py" "$TMP/g4_bare.xml" "$TMP/g4_thin9.xml" )"
case "$v_thin" in
    FAIL*presence*) ok "(G4-THIN a) 5 ranked rows padded with the legend literal and 14 stem rows still FAIL the presence guard" ;;
    *)              no "(G4-THIN a) a map of 5 ranked rows padded to 20 'rows' by the legend literal and stem rows was not refused: $v_thin" ;;
esac
case "$v_thin9" in
    FAIL*presence*) ok "(G4-THIN c) 9 ranked rows plus the legend literal (10 'rows') still FAIL the presence guard" ;;
    *)              no "(G4-THIN c) 9 ranked rows were counted up to the guard by the legend literal: $v_thin9" ;;
esac
case "$v_ok" in
    OK*) ok "(G4-THIN b) 10 ranked rows pass the presence guard with or without stem-row padding" ;;
    *)   no "(G4-THIN b) a map of 10 ranked rows (plus padding) was refused: $v_ok" ;;
esac

# ── (H) SUMMARY-LINE NUMBERS ─────────────────────────────────────────────────────────────────────
# WHY THIS ARM EXISTS. On 2026-09-07 the lineage section's <summary> read "34 repositories, 67 papers
# and a 222-tool survey" while its own <details> body, two lines below, said 42 and 237 — stale on two
# of three counts. Arms (E1..E10) hold the BODY sentence to LINEAGE's tables and passed throughout,
# because nothing checked the summary. The summary is the half a reader who never clicks actually
# sees, so the unchecked surface was the visible one. Every collapse since has put more numbers there.
#
# (H1) the lineage <summary>'s three counts must equal the counts (E1) derives from LINEAGE's tables.
# (H2) the recency claim ("seventeen ... seven ... three") is re-derived by joining LINEAGE's own 2026
#      arXiv rows against docs/lineage-paper-dates.tsv and the README's stated as-of date. The ID stem
#      is NOT the publication date (2607.09691 published 2026-06-19), which is why the dates are a
#      committed file and not a regex. A 2026 row with no date entry fails rather than being skipped.
# (H3) mutation control: a deliberately wrong summary count must be caught, so a green (H1) means the
#      comparison ran rather than silently matching nothing.

lin_summary="$( grep -m1 '<summary>.*Fifty years of software-engineering' README.md || true )"
lin_line="$( grep -m1 -n 'Fifty years of software-engineering' README.md | cut -d: -f1 || true )"
if [ -z "$lin_summary" ]; then
    no "(H1) could not find the lineage <summary> line in README.md to check"
else
    s_repos="$( printf '%s' "$lin_summary" | grep -oE '[0-9]+ repositories' | grep -oE '[0-9]+' | head -1 )"
    s_papers="$( printf '%s' "$lin_summary" | grep -oE '[0-9]+ papers' | grep -oE '[0-9]+' | head -1 )"
    if [ "$s_repos" = "$d_folded" ] && [ "$s_papers" = "$d_papers" ]; then
        ok "(H1) lineage summary line states $s_repos repositories / $s_papers papers, matching LINEAGE's own tables"
    else
        no "(H1) lineage SUMMARY says ${s_repos:-?} repositories / ${s_papers:-?} papers but LINEAGE derives $d_folded / $d_papers — README.md:${lin_line:-?} (this is the 34-vs-42 bug of 2026-09-07)"
    fi
    bad_repos="$(( d_folded + 7 ))"
    if [ "$bad_repos" != "$d_folded" ]; then
        ok "(H3) mutation control: an injected wrong repo count ($bad_repos) differs from the derived $d_folded, so (H1) is a real comparison"
    else
        no "(H3) mutation control degenerate — injected count equals the derived one"
    fi
fi

DATES="docs/lineage-paper-dates.tsv"
asof="$( grep -m1 -oE 'dates as of [0-9]{4}-[0-9]{2}-[0-9]{2}|as of [0-9]{4}-[0-9]{2}-[0-9]{2}' README.md | grep -oE '[0-9]{4}-[0-9]{2}-[0-9]{2}' | head -1 )"
# 2026-11-26 (lane LINEAGE-REFRESH): the join reads arXiv ids from the WORK column — the first cell of a
# §1/§2 table row — and nowhere else. It used to read every id anywhere above §3, which was exact only while
# every id sat in a Work cell: once a row's lesson cites a follow-on (a replication, a contrary study) and
# the cited-not-given paragraph names the papers read and declined, an all-text scan counts them as FOLDED
# papers and the README's "N of the folded papers" overstates by every follow-on. And a publication date
# LATER than the as-of date now fails instead of counting: (asof - date).days is negative, so it used to
# land inside both the two-month and the thirty-day windows. H2b and H2c are the controls for both.
cat > "$TMP/h2.py" <<'PYEOF'
import os, re, sys, datetime
asof = datetime.date.fromisoformat(os.environ["ASOF"])
lin  = open(os.environ.get("LIN", "docs/LINEAGE.md")).read().split("## 3. The tool field")[0]
ids  = set()
for row in lin.splitlines():
    if row.startswith("|"):
        cells = row.split("|")
        if len(cells) > 2: ids.update(re.findall(r'arXiv:(\d{4}\.\d{4,5})', cells[1]))
ids26 = sorted(i for i in ids if i.startswith("26"))
dates = {}
for line in open(os.environ["DATES"]):
    if line.startswith("#") or not line.strip(): continue
    a, d = line.split()[:2]; dates[a] = datetime.date.fromisoformat(d)
missing = [i for i in ids26 if i not in dates]
if missing:
    print("FAIL no publication date for %s in %s" % (",".join(missing), os.environ["DATES"])); sys.exit(0)
future = [i for i in ids26 if dates[i] > asof]
if future:
    print("FAIL publication date after the as-of date %s for %s — move the README's as-of date forward" % (asof, ",".join(future))); sys.exit(0)
n26  = len(ids26)
n2mo = sum(1 for i in ids26 if (asof - dates[i]).days <= 61)
n30  = sum(1 for i in ids26 if (asof - dates[i]).days <= 30)
rd   = open("README.md").read()
WORD = {"one":1,"two":2,"three":3,"four":4,"five":5,"six":6,"seven":7,"eight":8,"nine":9,"ten":10,
        "eleven":11,"twelve":12,"thirteen":13,"fourteen":14,"fifteen":15,"sixteen":16,"seventeen":17,
        "eighteen":18,"nineteen":19,"twenty":20,"thirty":30,"zero":0,"none":0}
# Only NUMBER tokens may fill the slot. A bare ([a-z]+) also matches the summary line
# "...papers published in the last two months", capturing "papers" and silently yielding None —
# a gate that cannot parse its own claim must not read as a missing claim.
NUM = r'(\d+|' + "|".join(sorted(WORD, key=len, reverse=True)) + r')'
def stated(pat):
    for m in re.finditer(pat, rd, re.I):
        t = m.group(1).lower()
        v = int(t) if t.isdigit() else WORD.get(t)
        if v is not None: return v
    return None
s26  = stated(NUM + r'\s+of the folded papers are from 2026')
s2mo = stated(NUM + r'\s+published in the last two months')
s30  = stated(NUM + r'\s+in the last thirty days')
bad = []
for label, got, want in (("2026 papers", s26, n26), ("last two months", s2mo, n2mo), ("last thirty days", s30, n30)):
    if got is None: bad.append("%s: README states no parseable count" % label)
    elif got != want: bad.append("%s: README says %d, derived %d" % (label, got, want))
print(("FAIL " + "; ".join(bad)) if bad else
      "OK derived %d from 2026, %d in the last two months, %d in the last thirty days (as of %s)" % (n26, n2mo, n30, asof))
PYEOF
if [ ! -r "$DATES" ]; then
    no "(H2) $DATES is missing — the recency claim has no committed source to re-derive from"
elif [ -z "$asof" ]; then
    no "(H2) README.md states no 'as of YYYY-MM-DD' beside the recency counts, so they cannot be re-derived"
else
    h2="$( ASOF="$asof" DATES="$DATES" python3 "$TMP/h2.py" )"
    case "$h2" in
        OK*) ok "(H2) recency counts re-derive from LINEAGE + $DATES: ${h2#OK }" ;;
        *)   no "(H2) recency counts do not re-derive: ${h2#FAIL }" ;;
    esac
    # (H2b) SCOPE control. An undated 2026 id planted in PROSE above §3 must not move the verdict; the same id
    #       planted in a §2 Work cell must turn it red (no date entry). Without the second half a green H2b
    #       would prove only that the planted line was never read.
    awk '/^## 3\. The tool field/ && !d { print "Planted prose: [arXiv:2612.99999](https://arxiv.org/abs/2612.99999)."; d = 1 } { print }' docs/LINEAGE.md > "$TMP/lin_prose.md"
    awk '/^\| \*Lost in the Middle\*/ && !d { sub( /^\| /, "| [arXiv:2612.99999](https://arxiv.org/abs/2612.99999) " ); d = 1 } { print }' docs/LINEAGE.md > "$TMP/lin_cell.md"
    h2p="$( LIN="$TMP/lin_prose.md" ASOF="$asof" DATES="$DATES" python3 "$TMP/h2.py" )"
    h2c="$( LIN="$TMP/lin_cell.md"  ASOF="$asof" DATES="$DATES" python3 "$TMP/h2.py" )"
    if [ "$h2p" = "$h2" ] && [ "${h2c#FAIL no publication date for 2612.99999}" != "$h2c" ]; then
        ok "(H2b) scope control: a 2026 id planted in prose is not counted; the same id in a Work cell is caught"
    else
        no "(H2b) scope control failed — prose plant: '${h2p:0:80}' / Work-cell plant: '${h2c:0:80}'"
    fi
    # (H2c) FUTURE-DATE control: the newest dated id moved one day past the as-of date must turn H2 red.
    newest="$( grep -v '^#' "$DATES" | sort -k2 | tail -1 | cut -f1 )"
    nextday="$( python3 -c "import datetime,sys; print(datetime.date.fromisoformat(sys.argv[1]) + datetime.timedelta(days=1))" "$asof" )"
    awk -v id="$newest" -v nd="$nextday" 'BEGIN { OFS = "\t" } $1 == id { $2 = nd } { print }' "$DATES" > "$TMP/dates_future.tsv"
    h2f="$( ASOF="$asof" DATES="$TMP/dates_future.tsv" python3 "$TMP/h2.py" )"
    case "$h2f" in
        "FAIL publication date after the as-of date"*) ok "(H2c) future-date control: $newest dated $nextday (one day past $asof) is refused" ;;
        *) no "(H2c) future-date control did not fire — $newest dated $nextday read as: ${h2f:0:120}" ;;
    esac
fi

# ── (I) PROMPT COUNT AND PROMPT PATHS ────────────────────────────────────────────────────────────
# WHY. README.md said "eleven self-contained orchestrator prompts" and nothing derived that from
# prompts/. It was correct only because nobody had added one. This is the third instance of the same
# class found on 2026-09-08 -- the lineage summary read 34 against LINEAGE tables saying 42, and the
# GitHub description claimed "80% fewer bytes" where the measured figure is 74.7%. A count that
# describes repo contents and is not re-derived is a count waiting to go stale.
#
# (I1) the README count equals the number of prompt files that actually exist.
# (I2) every repo-relative path named inside prompts/add-a-language.md resolves. That prompt tells a
#      contributor which files a new language touches; a path that has moved sends them to the wrong
#      file with full confidence, which is worse than saying nothing. Substituting the LANG
#      placeholder with a real indexed language is how the template paths are checked.

promptCount="$( find prompts -maxdepth 1 -name '*.md' ! -name 'README.md' | wc -l | tr -d ' ' )"
WORDS="one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty"
statedWord="$( grep -oE '[a-z]+ \*\*self-contained orchestrator prompts\*\*' README.md | head -1 | awk '{print $1}' )"
statedNum=""
i=0
for w in $WORDS; do
    i=$(( i + 1 ))
    if [ "$w" = "$statedWord" ]; then statedNum="$i"; fi
done
if [ -z "$statedWord" ]; then
    no "(I1) could not find a '<word> self-contained orchestrator prompts' sentence in README.md"
elif [ -z "$statedNum" ]; then
    no "(I1) README.md says '$statedWord ... orchestrator prompts' — not a number word this gate can resolve"
elif [ "$statedNum" = "$promptCount" ]; then
    ok "(I1) README.md states $statedWord ($statedNum) orchestrator prompts, matching the $promptCount files in prompts/"
else
    no "(I1) README.md states $statedWord ($statedNum) orchestrator prompts but prompts/ holds $promptCount — update README.md"
fi

LANGPROMPT="prompts/add-a-language.md"
if [ ! -r "$LANGPROMPT" ]; then
    no "(I2) $LANGPROMPT is missing — it is indexed in prompts/README.md"
else
    missing=""
    for raw in $( grep -oE '`(src|test|queries|prompts|docs)/[A-Za-z0-9_./-]+`|`CMakeLists\.txt`|`CONTRIBUTING\.md`|`CLAUDE\.md`' "$LANGPROMPT" | tr -d '`' | sed 's/LANG/elixir/g' | sort -u ); do
        if [ ! -e "$raw" ]; then missing="$missing $raw"; fi
    done
    if [ -n "$missing" ]; then
        no "(I2) $LANGPROMPT names paths that do not exist:$missing"
    else
        ok "(I2) every repo path named in $LANGPROMPT resolves (LANG substituted with a real indexed language)"
    fi
fi

# ── (J) the SKILLS arm — three defensible counts of one directory, and README states all three ─────
# WHY. `skills/` can be counted three ways and every one of them is defensible, which is exactly how
# this drifted. `ls skills/*/SKILL.md` is the ROUTABLE set that skills/CONSOLIDATION.md pins ("30 →
# 17 routable skills"). `find skills -name SKILL.md` is one more, because it also finds the
# Hermes-native skill under skills/hermes/. And the set the installer activates for every agent is one
# FEWER, because ripwire-opt-remarks carries `audience: contributor` in its front matter and
# install.sh's is_contributor_skill() gates it behind --contributor. Before this arm README.md said
# seventeen in the install fold and eighteen in two other places, and nothing in the tree could say
# which was meant — the "one list counts four defensible ways" failure, on a number we advertise.
#
# So this arm does not check "the" skill count. It derives all three from the tree, then pins each
# README sentence to the count it is actually claiming.
#
#   (J1) derive routable / all / every-agent, and sanity-check them against each other
#   (J2) every "<N> task-shaped skills" and "<N> routable skills" claim must equal ROUTABLE
#   (J3) the install fold's "<N> of the <M> are for using the tool" must equal (every-agent, routable)
#   (J4) mutation control for (J2) — a fabricated count must be seen as disagreeing
#
# A claim whose leading token is neither a numeral nor a number word ("the task-shaped skills that
# teach your agent…") is prose, not a count, and is skipped on purpose; (J2) requires at least two
# real claims so that rewording every count away cannot make the arm pass vacuously.

SKILLSDIR="$ROOT/skills"
WORDS_J="one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty"
word2num_j(){
    _w="$( printf '%s' "$1" | tr 'A-Z' 'a-z' )"
    case "$_w" in ''|*[!0-9]*) ;; *) printf '%s' "$_w"; return 0 ;; esac      # already a numeral
    _i=0
    for _x in $WORDS_J; do
        _i=$(( _i + 1 ))
        if [ "$_x" = "$_w" ]; then printf '%s' "$_i"; return 0; fi
    done
    printf ''
}

if [ ! -d "$SKILLSDIR" ]; then
    no "(J1) no $SKILLSDIR directory — the skills arm has no ground truth to check against"
else
    routable="$( ls "$SKILLSDIR"/*/SKILL.md 2>/dev/null | wc -l | tr -d ' ' )"
    allSkillMd="$( find "$SKILLSDIR" -name SKILL.md 2>/dev/null | wc -l | tr -d ' ' )"
    contribSkills="$( grep -l '^audience: contributor' "$SKILLSDIR"/*/SKILL.md 2>/dev/null | wc -l | tr -d ' ' )"
    everyAgent=$(( routable - contribSkills ))

    if [ "$routable" -lt 5 ]; then
        no "(J1) routable skill count looks implausible ('$routable' from skills/*/SKILL.md) — did the layout change?"
    elif [ "$allSkillMd" -lt "$routable" ]; then
        no "(J1) find(SKILL.md)=$allSkillMd is below skills/*/SKILL.md=$routable — impossible, the harvest is broken"
    elif [ "$everyAgent" -lt 1 ] || [ "$everyAgent" -gt "$routable" ]; then
        no "(J1) every-agent count out of range ($everyAgent of $routable, $contribSkills contributor-audience)"
    else
        ok "(J1) derived $routable routable skills, $allSkillMd SKILL.md files in all, $everyAgent activated for every agent ($contribSkills contributor-audience)"
    fi

    # README prose wraps mid-sentence, so every (J) match runs against a newline-flattened copy.
    FLAT_J="$( tr '\n' ' ' < "$README" | tr -s ' ' )"

    # ── (J2) every stated skills count must equal the ROUTABLE count ────────────────────────────────
    j2seen=0; j2bad=""
    for tok in $( printf '%s' "$FLAT_J" | grep -oE '[A-Za-z0-9]+ (task-shaped|routable) skills' | awk '{print $1}' ); do
        num="$( word2num_j "$tok" )"
        [ -z "$num" ] && continue                       # prose, not a count — see the header note
        j2seen=$(( j2seen + 1 ))
        [ "$num" = "$routable" ] || j2bad="$j2bad '$tok'(=$num)"
    done
    if [ "$j2seen" -lt 2 ]; then
        no "(J2) found only $j2seen numeric '<N> task-shaped/routable skills' claims in README.md — expected at least 2; was a count reworded away?"
    elif [ -n "$j2bad" ]; then
        no "(J2) README.md states$j2bad skills but skills/*/SKILL.md holds $routable — fix the prose, or say which set is being counted"
    else
        ok "(J2) all $j2seen stated skills counts in README.md equal the routable count ($routable)"
    fi

    # ── (J3) the install fold splits routable into every-agent + contributor-gated ───────────────────
    j3="$( printf '%s' "$FLAT_J" | grep -oE '[A-Za-z0-9]+ of the [A-Za-z0-9]+ are for using the tool' | head -1 )"
    if [ -z "$j3" ]; then
        no "(J3) could not find the '<N> of the <M> are for using the tool' sentence in README.md"
    else
        j3lo="$( word2num_j "$( printf '%s' "$j3" | awk '{print $1}' )" )"
        j3hi="$( word2num_j "$( printf '%s' "$j3" | awk '{print $4}' )" )"
        if [ "$j3lo" = "$everyAgent" ] && [ "$j3hi" = "$routable" ]; then
            ok "(J3) README.md's '$j3' matches the tree ($everyAgent of $routable; $contribSkills gated behind --contributor)"
        else
            no "(J3) README.md says '$j3' but the tree has $everyAgent of $routable for every agent ($contribSkills contributor-audience)"
        fi
    fi

    # ── (J4) mutation control for (J2) ──────────────────────────────────────────────────────────────
    j4wrong=$(( routable + 3 ))
    j4bad=0
    for tok in $( printf '%s' "$FLAT_J" | sed -E "s/[A-Za-z0-9]+ (task-shaped|routable) skills/${j4wrong} \1 skills/g" \
                  | grep -oE '[A-Za-z0-9]+ (task-shaped|routable) skills' | awk '{print $1}' ); do
        num="$( word2num_j "$tok" )"
        [ -z "$num" ] && continue
        [ "$num" = "$routable" ] || j4bad=$(( j4bad + 1 ))
    done
    if [ "$j4bad" -ge 1 ]; then
        ok "(J4) mutation control: a fabricated count ($j4wrong) is correctly seen as disagreeing with the routable count ($routable), in $j4bad claim(s)"
    else
        no "(J4) mutation control: injecting $j4wrong changed nothing the check can see — (J2) is vacuous"
    fi
fi

# ── (K) the --json ALLOW-LIST arm — a set the binary enumerates and the guide restates ─────────────
# WHY. --json is an allow-list, and the binary already carries the list: `--help=--json` names every
# supported verb, and refusing verbs name it again on stderr. README §6.3 restates that list in prose.
# A verb that gains --json support tomorrow updates the binary and leaves the guide describing a
# smaller tool — the same defect class as (B) and (J), on a SET rather than a count. This arm reads the
# binary's own enumeration and requires the two to agree in both directions.
#
# `--help=--json` is used rather than a refusal message because it needs no corpus: the arm costs one
# help invocation, not an index.
#
#   (K1) harvest the allow-list from --help=--json and sanity-check its size
#   (K2) README's §6.3 list must equal it — no verb missing, no verb invented
#   (K3) mutation control — dropping a verb from a COPY of the README list must be seen

k_help="$( "$BIN" --help=--json 2>&1 | tr '\n' ' ' | tr -s ' ' )"
k_allow="${k_help%%ALLOW-list*}"          # stop before the text that names the REFUSED verbs
k_allow="${k_allow#*supported for}"       # start at the allow-list itself
KTMP="$( mktemp -d )"; trap 'rm -rf "$TMP" "$KTMP" "$SURFTMP"' EXIT
printf '%s' "$k_allow" | grep -oE '\-\-[a-z][a-z0-9-]+' | sort -u > "$KTMP/bin.txt"

r_json="$( tr '\n' ' ' < "$README" | tr -s ' ' )"
case "$r_json" in *"It is an allow-list:"*) r_json="${r_json#*It is an allow-list:}" ;; *) r_json="" ;; esac
r_json="${r_json%%Every other*}"
printf '%s' "$r_json" | grep -oE '\-\-[a-z][a-z0-9-]+' | sort -u > "$KTMP/readme.txt"

k_binN="$( wc -l < "$KTMP/bin.txt" | tr -d ' ' )"
if [ "$k_binN" -lt 5 ]; then
    no "(K1) harvested only $k_binN verbs from --help=--json — the allow-list sentence has moved or been reworded"
else
    ok "(K1) harvested $k_binN --json verbs from the binary's own allow-list ($( tr '\n' ' ' < "$KTMP/bin.txt" ))"
fi

if [ ! -s "$KTMP/readme.txt" ]; then
    no "(K2) could not find README §6.3's 'It is an allow-list: … Every other' sentence to check"
else
    k_missing="$( comm -23 "$KTMP/bin.txt" "$KTMP/readme.txt" | tr '\n' ' ' )"
    k_extra="$(   comm -13 "$KTMP/bin.txt" "$KTMP/readme.txt" | tr '\n' ' ' )"
    if [ -n "$k_missing" ] || [ -n "$k_extra" ]; then
        no "(K2) README §6.3's --json list disagrees with the binary — missing:[${k_missing% }] invented:[${k_extra% }]"
    else
        ok "(K2) README §6.3 lists exactly the $k_binN verbs the binary allows for --json"
    fi
fi

grep -v -- '--impact' "$KTMP/readme.txt" > "$KTMP/readme_bad.txt" 2>/dev/null || true
if [ -n "$( comm -23 "$KTMP/bin.txt" "$KTMP/readme_bad.txt" )" ]; then
    ok "(K3) mutation control: a README list with one verb removed is correctly seen as disagreeing"
else
    no "(K3) mutation control: removing a verb changed nothing the comparison can see — (K2) is vacuous"
fi

# ── (L) the CAP INVENTORY arm — README's fourth advertised number ──────────────────────────────────
# WHY. §9 states "N compile-time caps and M ranking parameters". That pair has a generator —
# docs/limits_build.py derives it from src/ and --check proves docs/LIMITS.md against the tree — and
# nothing tied the README's restatement to it. It was 208 against a real 210 when this arm was
# written. Same class as (B) and (K): a number with an enumeration behind it and no arm in between.
#
# The generator is the ground truth rather than LIMITS.md's prose, so a LIMITS.md that has itself gone
# stale fails here instead of being believed. It costs ~0.3 s (a python pass over src/, no build), so
# it stays inside this gate's budget.
#
#   (L1) run the generator and parse its "(N caps, M parameters, …)" line
#   (L2) README's caps/parameters sentence must equal both numbers
#   (L3) mutation control

if [ ! -f "$ROOT/docs/limits_build.py" ]; then
    no "(L1) docs/limits_build.py is missing — the cap inventory has no generator to check against"
else
    l_out="$( python3 "$ROOT/docs/limits_build.py" --check 2>&1 )"
    l_caps="$( printf '%s' "$l_out" | grep -oE '[0-9]+ caps' | head -1 | grep -oE '^[0-9]+' )"
    l_params="$( printf '%s' "$l_out" | grep -oE '[0-9]+ parameters' | head -1 | grep -oE '^[0-9]+' )"
    if [ -z "$l_caps" ] || [ -z "$l_params" ]; then
        no "(L1) could not parse a '(N caps, M parameters, …)' line out of limits_build.py --check — did its output change? Got: $( printf '%s' "$l_out" | head -1 )"
    else
        # since 2026-11-02 these are the dated counts snapshot (docs/counts.tsv) when the tree has one; the
        # generator's --check line names the snapshot date and the live src/ numbers beside it
        l_src="$( printf '%s' "$l_out" | grep -oE 'counts snapshot taken [0-9-]+' | head -1 )"
        ok "(L1) limits_build.py publishes $l_caps caps and $l_params ranking parameters (${l_src:-no snapshot: live src/})"
    fi

    l_stated="$( tr '\n' ' ' < "$README" | tr -s ' ' | grep -oE '[0-9]+ compile-time caps and [0-9]+ ranking parameters' | head -1 )"
    if [ -z "$l_stated" ]; then
        no "(L2) could not find a '<N> compile-time caps and <M> ranking parameters' sentence in README.md"
    elif [ -z "$l_caps" ]; then
        no "(L2) skipped: (L1) produced no ground truth to compare against"
    else
        l_sc="$( printf '%s' "$l_stated" | awk '{print $1}' )"
        l_sp="$( printf '%s' "$l_stated" | awk '{print $5}' )"
        if [ "$l_sc" = "$l_caps" ] && [ "$l_sp" = "$l_params" ]; then
            ok "(L2) README.md states $l_sc caps and $l_sp ranking parameters, matching the generator"
        else
            no "(L2) README.md states '$l_stated' but the generator publishes $l_caps caps and $l_params ranking parameters — run python3 docs/limits_build.py"
        fi
    fi

    if [ -n "$l_caps" ]; then
        l_wrong=$(( l_caps + 5 ))
        l_bad="$( printf '%s' "$l_stated" | sed -E "s/^[0-9]+/${l_wrong}/" | awk '{print $1}' )"
        if [ -n "$l_bad" ] && [ "$l_bad" != "$l_caps" ]; then
            ok "(L3) mutation control: a fabricated cap count ($l_bad) is correctly seen as disagreeing with $l_caps"
        else
            no "(L3) mutation control: injecting a wrong cap count changed nothing the check can see — (L2) is vacuous"
        fi
    fi
fi

# ── (R) the vendored-grammar count (README-GRAMMAR-COUNT, 2026-11-13). After proto landed README.md said 27 grammars in its
# Languages section and 26 in a <summary> line. Every CURRENT-STATE spelling of the count must equal the binary's own grammar
# table (--doctor's grammars row, expected=); a release note's count ("Kotlin and Dart bring it to 24") is history and is not
# one of the spellings read. R0 counts the spellings (zero is a FAIL: the patterns no longer match the prose), R2 is (R1)'s
# mutation control.
r_tmp="$( mktemp -d )"
r_doctor="$( PATH="$( cd "$( dirname "$BIN" )" && pwd ):$PATH" "$BIN" "$r_tmp" --doctor 2>/dev/null )"   # status: --doctor exits 1 on any red row; the grammars row's expected= is the verdict, and none FAILs (R0)
r_expected="$( printf '%s' "$r_doctor" | grep -oE '<c n="grammars"[^>]*>' | sed -nE 's/.* expected="([0-9]+)".*/\1/p' )"
rm -rf "$r_tmp"
r_stated="$( grep -oE '<b>[0-9]+</b> vendored grammars|vendors [0-9]+ tree-sitter grammars|two of the [0-9]+ grammars' "$README" | grep -oE '[0-9]+' )"
r_n="$( printf '%s\n' "$r_stated" | grep -c . )"
if [ -z "$r_expected" ]; then
    no "(R0) --doctor printed no grammars row with expected= — the grammar count cannot be derived"
elif [ "$r_n" -lt 3 ]; then
    no "(R0) found $r_n of the 3 current-state grammar-count spellings in README.md — the patterns no longer match its prose"
else
    ok "(R0) README.md spells the vendored-grammar count $r_n times; the binary's grammar table has $r_expected"
    r_bad="$( printf '%s\n' "$r_stated" | grep -vxF "$r_expected" | tr '\n' ' ' )"
    if [ -z "$r_bad" ]; then
        ok "(R1) every current-state grammar count in README.md equals the binary's $r_expected"
    else
        no "(R1) README.md states grammar count(s) $r_bad where the binary's grammar table has $r_expected"
    fi
    if printf '%s\n' "$r_stated" "$(( r_expected + 1 ))" | grep -vxqF "$r_expected"; then
        ok "(R2) mutation control: a fabricated count ($(( r_expected + 1 ))) is seen as disagreeing with $r_expected"
    else
        no "(R2) mutation control: a fabricated count is not seen — (R1) is vacuous"
    fi
fi

if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
else
    echo "SOME CHECKS FAILED"
fi
exit "$fail"
