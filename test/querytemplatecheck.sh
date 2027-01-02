#!/usr/bin/env bash
# querytemplatecheck.sh — the QUERY-TEMPLATE strip of the routed --for task (src/querytemplate.h stripBoilerplate / segment).
#
# THE CONTRACT THIS PINS:
#   STRIP  a reporter-instruction comment `<!-- … -->` closed by `-->` in a long pasted task is cut before any ranker reads the
#          task: its words rank nothing (A1), and the answer equals the one for the task without the comment (A2).
#   KEEP   an UNTERMINATED `<!--` is prose ("HTML comments <!-- inside a script block …"): the words after it still rank (B1,
#          PR #1038 review B1 / fixture fx4: the opener used to delete the rest of the task). A `<!-- … -->` written inside an
#          inline `code` run is quoted markup, not a comment: its words still rank (C1), also after a lone ` inside a
#          ``double-backtick`` run, which only a matching run closes (C2). The text after the list's FINAL
#          checkbox item ("- [x] I searched existing issues. The parser crashes …") is the issue body, not the item (D1, D2).
#   Every arm first proves its premise — that the words in question decide the rank — and FAILS on zero rows.
#
# Usage:  bash test/querytemplatecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/querytemplatecheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" querytemplatecheck   # a binary that cannot run fails every arm: stop before them
echo "querytemplatecheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX/pkg"
cat > "$FIX/pkg/sanitizer.py" <<'PY'
def strip_script_comment_markers(script):
    """Tokenizer for script blocks: drop event handler attributes and keep the sanitizer from treating the rest of the script as a comment."""
    return script
PY
cat > "$FIX/pkg/comments.py" <<'PY'
def html_comments(text):
    """HTML comments helper."""
    return text
def render_comments_html(text):
    """Render HTML comments."""
    return text
PY
cat > "$FIX/pkg/reporter.py" <<'PY'
def collect_reporter_environment(platform):
    """Collect the reporter environment: platform, interpreter, installed packages, operating system release."""
    return platform
PY

cat > "$FIX/pkg/editor.py" <<'PY'
def save_post_preview(post):
    """Save the post typed into the editor box and show the preview of the page; the saved post must match the preview."""
    return post
PY
cat > "$FIX/pkg/docs.py" <<'PY'
def update_release_notes_page(page):
    """Update the documentation page and the release notes about the rendering pipeline."""
    return page
PY

cat > "$FIX/pkg/parser.py" <<'PY'
def parse_value(raw):
    """Parse one raw value; empty input must not crash the parser."""
    return raw
PY

ids(){ grep -o '<cand r="[0-9]*" [^>]* id="[^"]*"' | sed -E 's/.* id="([^"]*)"$/\1/'; }
cand(){ "$BIN" "$FIX" --no-cache --for="$1" --format=candidates --top-k=10 2>/dev/null; }
rankOf(){ printf '%s\n' "$1" | grep -nxF "$2" | head -1 | cut -d: -f1; }
gold='strip_script_comment_markers'
envfn='collect_reporter_environment'

# ---- A: a closed template comment is stripped ------------------------------------------------------------------------
BODY='The sanitizer renders html comments badly: comments inside a script block are shown as html comments to the reader and the rendered comments html loses the surrounding markup when the page is sanitized for display.'
CMT='Please collect the reporter environment: platform, interpreter, installed packages and the operating system release.'
WITH="$BODY <!-- $CMT --> Thanks."
PLAIN="$BODY $CMT Thanks."
GONE="$BODY Thanks."
wIds="$( cand "$WITH" | ids )"; pIds="$( cand "$PLAIN" | ids )"; gIds="$( cand "$GONE" | ids )"
nW="$( printf '%s' "$wIds" | grep -c . )"; nP="$( printf '%s' "$pIds" | grep -c . )"
pr="$( rankOf "$pIds" "$envfn" )"
if [ "$nP" -gt 0 ] && [ -n "$pr" ]; then ok "A0 premise: the comment's words written as prose rank $envfn (r=$pr of $nP rows)"; else no "A0 premise: the comment's words as prose do not rank $envfn ($nP rows) — the arm proves nothing"; fi
wr="$( rankOf "$wIds" "$envfn" )"
if [ "$nW" -gt 0 ] && [ "$pr" = 1 ] && [ "${wr:-99}" != 1 ]; then ok "A1 inside <!-- … --> the same words no longer lead: $envfn r=1 as prose, r='${wr:-absent}' of $nW rows inside the comment"; else no "A1 the closed comment was not stripped ($nW rows; $envfn at r='${wr:-absent}', as prose r='${pr:-absent}')"; fi
if [ "$nW" -gt 0 ] && [ "$wIds" = "$gIds" ]; then ok "A2 the answer equals the task with the comment deleted"; else no "A2 the answer differs from the task with the comment deleted"; fi

# ---- B: an unterminated opener is prose (review B1, fixture fx4) -----------------------------------------------------
B='HTML comments <!-- inside a script block are not handled by the sanitizer: the tokenizer treats the rest of the script as a comment and silently drops the event handler attributes that follow, so the sanitizer output keeps unsafe markup in the script block.'
BCUT='HTML comments'
bIds="$( cand "$B" | ids )"; cIds="$( cand "$BCUT are a recurring pain point in the rendering pipeline and the documentation page about them is out of date; please update that page and mention the change in the release notes too, thanks a lot for looking." | ids )"
nB="$( printf '%s' "$bIds" | grep -c . )"
cr="$( rankOf "$cIds" "$gold" )"
if [ "${cr:-99}" != 1 ]; then ok "B0 premise: without the words after <!-- the gold is not r=1 (r='${cr:-absent}')"; else no "B0 premise: the gold is r=1 without the words after <!-- — the arm proves nothing"; fi
br="$( rankOf "$bIds" "$gold" )"
if [ "$nB" -gt 0 ] && [ "$br" = 1 ]; then ok "B1 an unterminated <!-- keeps the words after it: $gold r=1 of $nB rows"; else no "B1 an unterminated <!-- dropped the rest of the task: $gold at r='${br:-absent}' of $nB rows"; fi

# ---- C: a comment inside an inline code run is quoted markup ---------------------------------------------------------
C='The page cleaner mishandles markup like `<!-- tokenizer drops event handler attributes in script blocks -->` when it is pasted into a post; the preview looks right but the saved post is different from what was typed into the editor box.'
CWORDS='The page cleaner mishandles markup like `tokenizer drops event handler attributes in script blocks` when it is pasted into a post; the preview looks right but the saved post is different from what was typed into the editor box.'
CGONE='The page cleaner mishandles markup like `x` when it is pasted into a post; the preview looks right but the saved post is different from what was typed into the editor box, and nobody can tell why.'
kIds="$( cand "$C" | ids )"; kwIds="$( cand "$CWORDS" | ids )"; kgIds="$( cand "$CGONE" | ids )"
nK="$( printf '%s' "$kIds" | grep -c . )"
kw="$( rankOf "$kwIds" "$gold" )"; kg="$( rankOf "$kgIds" "$gold" )"
if [ -n "$kw" ] && [ "$kw" -lt "${kg:-99}" ]; then ok "C0 premise: the backticked words decide the rank ($gold r=$kw with them, r='${kg:-absent}' without)"; else no "C0 premise: the backticked words do not move $gold (r='${kw:-absent}' with, '${kg:-absent}' without) — the arm proves nothing"; fi
if [ "$nK" -gt 0 ] && [ "$kIds" = "$kwIds" ]; then ok "C1 a backticked <!-- … --> keeps its words: the answer equals the same words without the markers ($gold r='$( rankOf "$kIds" "$gold" )' of $nK rows)"; else no "C1 a backticked <!-- … --> was stripped: $gold at r='$( rankOf "$kIds" "$gold" )' of $nK rows (r=$kw with the bare words)"; fi
# C2: a ``double-backtick`` span holding a lone ` before the comment — only a two-backtick run closes it (PR #1038 review)
C2='The page cleaner mishandles markup like ``a ` <!-- tokenizer drops event handler attributes in script blocks -->`` when it is pasted into a post; the preview looks right but the saved post is different from what was typed into the editor box.'
C2W='The page cleaner mishandles markup like ``a ` tokenizer drops event handler attributes in script blocks`` when it is pasted into a post; the preview looks right but the saved post is different from what was typed into the editor box.'
k2Ids="$( cand "$C2" | ids )"; k2wIds="$( cand "$C2W" | ids )"
nK2="$( printf '%s' "$k2Ids" | grep -c . )"
if [ "$nK2" -gt 0 ] && [ "$k2Ids" = "$k2wIds" ] && [ "$( rankOf "$k2Ids" "$gold" )" = "$( rankOf "$k2wIds" "$gold" )" ]; then ok "C2 a lone backtick inside a \`\`code\`\` span does not close it: the <!-- … --> there keeps its words ($gold r='$( rankOf "$k2Ids" "$gold" )' of $nK2 rows)"; else no "C2 a lone backtick closed the \`\`code\`\` span and the quoted comment was stripped: $gold at r='$( rankOf "$k2Ids" "$gold" )' of $nK2 rows (r='$( rankOf "$k2wIds" "$gold" )' with the bare words)"; fi

# ---- D: the text after the list's FINAL checkbox item is the issue, not the item (CodeRabbit querytemplate.h:190) -------
DT='The rendering of saved posts went wrong for several of our users this week after they upgraded, and the reports all came from the same issue template with its checklist of ticked boxes filled in by the reporter.'
D="$DT - [x] I searched existing issues. The parser crashes in parse_value() on empty input."
dIds="$( cand "$D" | ids )"; dgIds="$( cand "$DT - [x] I searched existing issues." | ids )"
nD="$( printf '%s' "$dIds" | grep -c . )"
dg="$( rankOf "$dgIds" parse_value )"; dr="$( rankOf "$dIds" parse_value )"
if [ "${dg:-99}" != 1 ]; then ok "D0 premise: without the body after the final item parse_value is not r=1 (r='${dg:-absent}')"; else no "D0 premise: parse_value is r=1 without the body — the arm proves nothing"; fi
if [ "$nD" -gt 0 ] && [ "$dr" = 1 ]; then ok "D1 the body after a completed final checkbox item is kept: parse_value r=1 of $nD rows"; else no "D1 the body after the final checkbox item was dropped: parse_value at r='${dr:-absent}' of $nD rows"; fi
DN="$DT
- [x] I searched existing issues
The parser crashes in parse_value() on empty input."
dnr="$( rankOf "$( cand "$DN" | ids )" parse_value )"
if [ "$dnr" = 1 ]; then ok "D2 with its newline kept, the final item ends at its line end: parse_value r=1"; else no "D2 the line after the final checkbox item was dropped: parse_value at r='${dnr:-absent}'"; fi

# ---- X: determinism ---------------------------------------------------------------------------------------------------
x1="$( cand "$B" )"; x2="$( cand "$B" )"
if [ -n "$x1" ] && [ "$x1" = "$x2" ]; then ok "X1 deterministic"; else no "X1 two runs differ, or the answer is empty"; fi

if [ "$fail" -eq 0 ]; then echo "querytemplatecheck: ALL PASS"; else echo "querytemplatecheck: FAIL"; fi
exit "$fail"
