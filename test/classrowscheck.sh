#!/usr/bin/env bash
# classrowscheck.sh — the CLASS-ROWS pass of the routed --for ranking (src/forclassrows.h applyClassRows).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the pass off, RIPWIRE_CLASSROWS=0, which is the pre-pass behavior;
# [G] arms are negatives that must hold either way):
#
#   TRIGGER  RIPWIRE_CLASSROWS="<tail|member|after>,<window>[,<minChars>]" and a routed subtoken+body task at least
#            minChars long whose top `window` rows hold a class / struct / interface row.
#   WHAT     tail/member: the container row leaves the head and sits directly below it; a container that is its file's
#            first row is replaced in its slot by a member function of the same file. after: the container sits directly
#            after its member. The answer's header says so ("[class rows: ...").
#   NOT      the pass never changes the ORDER OF FILES (first appearance of each file), never drops or adds a row, and does
#            nothing (byte-identical) when `0`, when malformed (plus one stderr line), or on a short task. Unset is the
#            built-in default, tail,10 (round 3).
#
# Arms (fixture created at runtime in a temp dir):
#   A1 [P] tail,3:   the class row leaves the top 3 and is at rank 4; its member takes its slot; the note is in the --for header
#   A2 [P] after,3:  the class row is directly after its member
#   B1 [G] file order (first appearance per file) identical to the pass off, in every mode
#   B2 [G] the candidate rows are a permutation of the pass-off rows (nothing dropped or added)
#   C1 [G] `0` == malformed (byte-identical), and malformed says so on stderr; unset == tail,10 (the default)
#   C2 [G] a task shorter than minChars is byte-identical to the pass off
#   N1 [G] a container the task NAMES (backticked `ShoppingCart`, the index's only symbol of that name) keeps its slot under
#          tail,3: at or above its pass-off rank, and no "[class rows:" note (PR #1038 review S1)
#   T1 [G] a TIE across the head boundary (review S2, fixture fx5: three files of identical-score helpers): the yielded container
#          lands at rank window+1 exactly, not below the tied rows past the head, and the file order is the pass-off order
#   D1 [G] a container whose file holds only bodyless member DECLARATIONS (a C++ class in a header) has no stand-in: it keeps its
#          slot under tail,3, and no "[class rows:" note (CodeRabbit forclassrows.h:192)
#   L1 [G] with the learned reranker and stage 2 ON (both run after this pass): the pass still runs and says so, and the two only
#          reorder — the candidate rows are a permutation of the rows with both off, nothing dropped or added
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/classrowscheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/classrowscheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
export RIPWIRE_CLASSROWS=0   # every unprefixed run is the pass OFF; C1 checks the unset default explicitly
export RIPWIRE_LTR=0         # the learned reranker (forltrrerank.h) runs AFTER this pass and reorders the head it placed;
                             # every arm pins this pass's own placement, L1 checks the two compose (reorder only)
export RIPWIRE_STAGE2=0      # stage 2 (forstage2.h, on by default) runs after the reranker and re-picks the head: held off for the same
                             # reason; L1 runs the whole default (reranker and stage 2 on)
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" classrowscheck   # a binary that cannot run fails every arm: stop before them
echo "classrowscheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX/shop" "$FIX/util"
cat > "$FIX/shop/cart.py" <<'PY'
class ShoppingCart:
    """Shopping cart: holds cart items, computes the cart total, applies a discount coupon to the cart."""

    def apply_coupon(self, coupon):
        """Apply a discount coupon to the cart total."""
        return coupon

    def unrelated_helper(self):
        return 0
PY
cat > "$FIX/shop/checkout.py" <<'PY'
def checkout_cart(cart):
    """Checkout the shopping cart: charge the cart total after the discount coupon."""
    return cart

def refund_cart(cart):
    """Refund a shopping cart order."""
    return cart
PY
cat > "$FIX/util/money.py" <<'PY'
def format_total(total):
    """Format a cart total as money."""
    return str(total)

def round_discount(discount):
    """Round a coupon discount."""
    return discount
PY

LONG="The shopping cart total is wrong when a discount coupon is applied to the cart. Steps: add two cart items, apply the coupon, look at the cart total at checkout; the discount coupon is applied twice to the shopping cart total and the checkout charges the wrong amount. Expected the coupon discount once."
SHORT="shopping cart coupon"

cand(){ "$BIN" "$FIX" --for="$1" --format=candidates --top-k=40 2>"$TMP/err"; }
ids(){ grep -o ' id="[^"]*"' | sed 's/ id="//; s/"$//'; }
files_in_order(){ awk -F'::' '!seen[$1]++ { print $1 }'; }

OFF="$( cand "$LONG" | ids )"
TAIL="$( RIPWIRE_CLASSROWS=tail,3 cand "$LONG" | ids )"
AFTER="$( RIPWIRE_CLASSROWS=after,3 cand "$LONG" | ids )"
MEMBER="$( RIPWIRE_CLASSROWS=member,3 cand "$LONG" | ids )"
cls='shop/cart.py::ShoppingCart::ShoppingCart'
mem='shop/cart.py::ShoppingCart::apply_coupon'
pos(){ printf '%s\n' "$1" | grep -nxF "$2" | head -1 | cut -d: -f1; }

offPos="$( pos "$OFF" "$cls" )"
if [ -n "$offPos" ] && [ "$offPos" -le 3 ]; then
    echo "  (fixture: pass off, the class row is at rank $offPos)"
else
    no "fixture precondition: with the pass off the class row should be in the top 3 (got rank '${offPos:-absent}')"
    printf '%s\n' "$OFF" | head -6 | sed 's/^/      /'
fi

# A1 [P]
tp="$( pos "$TAIL" "$cls" )"; tm="$( pos "$TAIL" "$mem" )"
if [ "$tp" = "4" ] && [ -n "$tm" ] && [ "$tm" -le 3 ]; then ok "A1 tail,3: class row at rank 4, its member at rank $tm"; else no "A1 tail,3: class row at rank '${tp:-absent}' (want 4), member at '${tm:-absent}' (want <=3)"; fi
note="$( RIPWIRE_CLASSROWS=tail,3 "$BIN" "$FIX" --for="$LONG" 2>/dev/null | grep -c '\[class rows: ' )"
if [ "$note" -ge 1 ]; then ok "A1 the --for header discloses the reorder"; else no "A1 no '[class rows:' note in the --for answer"; fi
# A2 [P]
ap="$( pos "$AFTER" "$cls" )"; am="$( pos "$AFTER" "$mem" )"
if [ -n "$ap" ] && [ -n "$am" ] && [ "$ap" = "$(( am + 1 ))" ] && [ "$am" = "$offPos" ]; then ok "A2 after,3: member takes rank $am, class row directly after it"; else no "A2 after,3: member '${am:-absent}', class '${ap:-absent}' (want member at $offPos, class right after)"; fi

# B1 / B2 [G]
offFiles="$( printf '%s\n' "$OFF" | files_in_order )"
for m in TAIL AFTER MEMBER; do
    v="${!m}"
    if [ "$( printf '%s\n' "$v" | files_in_order )" = "$offFiles" ]; then ok "B1 $m: file order unchanged"; else no "B1 $m: file order changed"; fi
    if [ "$( printf '%s\n' "$v" | sort )" = "$( printf '%s\n' "$OFF" | sort )" ]; then ok "B2 $m: same rows, reordered only"; else no "B2 $m: the row set changed"; fi
done

# C1 [G]
u="$( unset RIPWIRE_CLASSROWS; cand "$LONG" )"; d="$( RIPWIRE_CLASSROWS=tail,10 cand "$LONG" )"
z="$( RIPWIRE_CLASSROWS=0 cand "$LONG" )"; bad="$( RIPWIRE_CLASSROWS=sideways,3 cand "$LONG" )"
if [ "$z" = "$bad" ]; then ok "C1 0 == malformed"; else no "C1 0/malformed differ"; fi
if [ -n "$u" ] && [ "$u" = "$d" ]; then ok "C1 unset == tail,10 (the built-in default)"; else no "C1 unset is not tail,10"; fi
RIPWIRE_CLASSROWS=sideways,3 "$BIN" "$FIX" --for="$LONG" --format=candidates >/dev/null 2>"$TMP/err2"
if grep -q 'RIPWIRE_CLASSROWS is set but malformed' "$TMP/err2"; then ok "C1 malformed knob reported on stderr"; else no "C1 malformed knob not reported"; fi
# C2 [G]
if [ "$( cand "$SHORT" )" = "$( RIPWIRE_CLASSROWS=tail,3 cand "$SHORT" )" ]; then ok "C2 short task byte-identical"; else no "C2 short task changed under the pass"; fi

# N1 [G] — the task names the container: it never yields (RIPWIRE_ROWSIGNAL=0 isolates this pass)
NAMED="${LONG/The shopping cart total/The \`ShoppingCart\` total}"
[ "$NAMED" != "$LONG" ] || no "N1 fixture: the named task was not built"
nOff="$( RIPWIRE_ROWSIGNAL=0 cand "$NAMED" | ids )"; nOn="$( RIPWIRE_ROWSIGNAL=0 RIPWIRE_CLASSROWS=tail,3 cand "$NAMED" | ids )"
npOff="$( pos "$nOff" "$cls" )"; npOn="$( pos "$nOn" "$cls" )"
nNote="$( RIPWIRE_ROWSIGNAL=0 RIPWIRE_CLASSROWS=tail,3 "$BIN" "$FIX" --for="$NAMED" 2>/dev/null | grep -c '\[class rows: ' )"
if [ -n "$npOff" ] && [ "$npOff" -le 3 ] && [ -n "$npOn" ] && [ "$npOn" -le "$npOff" ] && [ "$nNote" -eq 0 ]; then
    ok "N1 a task-named container keeps its slot: rank $npOff off, $npOn on, no class-rows note"
else
    no "N1 a task-named container moved: rank '${npOff:-absent}' off (want <=3), '${npOn:-absent}' on (want <= off), notes=$nNote (want 0)"
fi

# T1 [G] — ties across the head boundary (fx5 shape)
TFX="$TMP/tie"; mkdir -p "$TFX/pkg"
printf 'class Truncator:\n    """Truncate a string to a number of characters or words."""\n    def words(self, num, html=False):\n        """Truncate the text to num words, keeping html tags balanced."""\n        return self._truncate_html(num, html)\n    def chars(self, num):\n        """Truncate to num characters."""\n        return num\n' > "$TFX/pkg/text.py"
for f in a b c; do
    for n in 1 2 3 4; do printf 'def escape_entities_%s(text):\n    """Escape html entities in the text output string when words break."""\n    return text\n\n' "$n"; done > "$TFX/pkg/${f}_esc.py"
done
TT="The Truncator class mangles HTML entities when the text is truncated to a number of words; truncating html text with entities should keep the entities intact and never break them in the middle of the output string."
tcand(){ RIPWIRE_ROWSIGNAL=0 "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=16 2>/dev/null | grep -o '<cand [^>]*>' | sed -E 's/.* id="([^"]*)".* p="([^"]*)".*/\2|\1/'; }
tOff="$( tcand )"; tOn="$( RIPWIRE_CLASSROWS=tail,10 tcand )"
tcls='pkg/text.py|pkg/text.py::Truncator::Truncator'
tpOff="$( pos "$tOff" "$tcls" )"; tpOn="$( pos "$tOn" "$tcls" )"
tFilesOff="$( printf '%s\n' "$tOff" | cut -d'|' -f1 | awk '!seen[$0]++' )"; tFilesOn="$( printf '%s\n' "$tOn" | cut -d'|' -f1 | awk '!seen[$0]++' )"
tOffRaw="$( RIPWIRE_ROWSIGNAL=0 "$BIN" "$TFX" --no-cache --for="$TT" --format=candidates --top-k=16 2>/dev/null )"
s10="$( printf '%s' "$tOffRaw" | grep -o '<cand r="10" s="[^"]*"' | sed 's/.* s=//' )"; s11="$( printf '%s' "$tOffRaw" | grep -o '<cand r="11" s="[^"]*"' | sed 's/.* s=//' )"
if [ "${tpOff:-99}" -le 10 ] && [ "$( printf '%s\n' "$tOn" | grep -c . )" -ge 12 ] && [ -n "$s10" ] && [ "$s10" = "$s11" ]; then
    echo "  (fixture: pass off, the class row is at rank $tpOff of $( printf '%s\n' "$tOn" | grep -c . ) rows; ranks 10 and 11 tie at s=$s10)"
else
    no "T1 fixture precondition: class row off at '${tpOff:-absent}' (want <=10) with 12+ rows, ranks 10/11 tied (s=${s10:-none}/${s11:-none})"
fi
if [ "$tpOn" = 11 ]; then ok "T1 a yielded container lands just below the head (rank 11) across a tie"; else no "T1 the yielded container is at rank '${tpOn:-absent}', not 11 — the tied rows past the head sorted above it"; fi
if [ -n "$tFilesOff" ] && [ "$tFilesOn" = "$tFilesOff" ]; then ok "T1 file order unchanged across the tie"; else no "T1 file order changed: off [$( echo $tFilesOff )] on [$( echo $tFilesOn )]"; fi

# D1 [G] — a declaration is no replacement (RIPWIRE_ROWSIGNAL=0 isolates this pass)
DFX="$TMP/decl"; mkdir -p "$DFX/gfx"
printf '// Widget: the glyph atlas widget; rebuilds the atlas texture and uploads glyphs.\nclass Widget {\npublic:\n    // Rebuild the glyph atlas texture when the font cache grows.\n    void rebuildAtlas();\n    // Upload new glyphs into the atlas texture.\n    void uploadGlyphs();\n};\n' > "$DFX/gfx/widget.hpp"
printf '// Draw text with the glyph atlas texture.\nvoid drawText(int x) { (void)x; }\n// Measure text width from glyph metrics.\nint measureText(int x) { return x; }\n' > "$DFX/gfx/draw.cpp"
DT="The glyph atlas Widget rebuilds the whole atlas texture whenever the font cache grows, and every new glyph triggers a full texture upload instead of a sub rectangle update, so drawing text stalls when many new glyphs appear at once."
dcand(){ RIPWIRE_ROWSIGNAL=0 "$BIN" "$DFX" --no-cache --for="$DT" --format=candidates --top-k=10 2>/dev/null | ids; }
dOff="$( dcand )"; dOn="$( RIPWIRE_CLASSROWS=tail,3 dcand )"
dcls='gfx/widget.hpp::Widget::Widget'
dpOff="$( pos "$dOff" "$dcls" )"; dpOn="$( pos "$dOn" "$dcls" )"
dNote="$( RIPWIRE_ROWSIGNAL=0 RIPWIRE_CLASSROWS=tail,3 "$BIN" "$DFX" --no-cache --for="$DT" 2>/dev/null | grep -c '\[class rows: ' )"
dDecl="$( printf '%s\n' "$dOff" | grep -c '^gfx/widget.hpp::Widget::' )"
if [ "${dpOff:-99}" -le 3 ] && [ "$dDecl" -ge 2 ]; then
    echo "  (fixture: pass off, the class row is at rank $dpOff; $(( dDecl - 1 )) member declaration row(s) rank)"
else
    no "D1 fixture precondition: class row off at '${dpOff:-absent}' (want <=3) with member declaration rows ranked ($(( dDecl - 1 )))"
fi
if [ -n "$dpOn" ] && [ "$dpOn" = "$dpOff" ] && [ "$dNote" -eq 0 ]; then ok "D1 no declaration stands in for the container: rank $dpOff off, $dpOn on, no note"; else no "D1 a declaration replaced the container: rank '${dpOff:-absent}' off, '${dpOn:-absent}' on, notes=$dNote (want same rank, 0)"; fi

# L1 [G] — composition with the learned reranker and stage 2 (both unset = their defaults, on for an issue-sized routed task)
lOff="$( RIPWIRE_CLASSROWS=tail,3 cand "$LONG" | ids | sort )"; lOn="$( unset RIPWIRE_LTR RIPWIRE_STAGE2; RIPWIRE_CLASSROWS=tail,3 cand "$LONG" | ids | sort )"
lHdr="$( unset RIPWIRE_LTR RIPWIRE_STAGE2; RIPWIRE_CLASSROWS=tail,3 "$BIN" "$FIX" --for="$LONG" 2>/dev/null )"
lNote="$( printf '%s' "$lHdr" | grep -c '\[class rows: ' )"; lLtr="$( printf '%s' "$lHdr" | grep -c '\[learned rerank: ' )"
if [ "$lLtr" -ge 1 ] && [ -n "$lOff" ] && [ "$lOn" = "$lOff" ] && [ "$lNote" -ge 1 ]; then ok "L1 reranker on (it fired): the class-rows pass still runs (note kept) and the rows are a permutation"
else no "L1 reranker on: fired=$lLtr, class-rows notes=$lNote, rows equal as a set: $( [ "$lOn" = "$lOff" ] && echo yes || echo no )"; fi

# X1 / X2 [G]
a="$( RIPWIRE_CLASSROWS=tail,3 "$BIN" "$FIX" --for="$LONG" 2>/dev/null )"; b="$( RIPWIRE_CLASSROWS=tail,3 "$BIN" "$FIX" --for="$LONG" 2>/dev/null )"
if [ "$a" = "$b" ]; then ok "X1 deterministic"; else no "X1 two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$a" | xmllint --noout - 2>/dev/null; then ok "X2 xmllint well-formed"; else no "X2 xmllint rejects the answer"; fi
fi

if [ "$fail" -eq 0 ]; then echo "classrowscheck: ALL PASS"; else echo "classrowscheck: FAIL"; fi
exit "$fail"
