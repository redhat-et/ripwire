#!/usr/bin/env bash
# precisionledgercheck.sh -- docs/precision_ledger.tsv and its drift gate (docs/precision_ledger.py --check).
#
# WHY THIS GATE EXISTS. Each --quality-delta cell (kind, facet, language) earns its gate with labelled evidence.
# Without one record, every lane invented its own PREREG format and the "which language gates what" table went
# stale. The ledger holds the counts; --check reads what the tree gates (src/lang.h, src/langfacts.h,
# src/looplang_*.h, the kinds table in docs/QUALITY_DELTA_KINDS.md) and fails when the two disagree.
#
# Arms. Each negative arm plants one defect in a scratch copy and must see the FAIL line that names it (a crash, or
# a FAIL for some other reason, does not count):
#   (P1) the tree's ledger passes --check and holds rows; (P2) the table prints one line per row and lists the
#   gating cells with no row (format-arity among them); (P3) a blind row meeting the bar in a cell that does not
#   gate is printed as PROMOTE.
#   (N1) a super-linear table flipped without a ledger edit (py, and ts which also binds js); (N2) the same flip
#   hidden behind a planted comment that still says Off; (N3) a per-language tangle gate set to Minor in langfacts.h;
#   (N4) a `gate` cell with no blind row meeting the bar (a blind row, and a replay row); (N5) a gate-unproven cell
#   whose small blind sample is all wrong; (N6) a blind row with a blank count; (N7) a blind row with no labels
#   reference; (N8) a count that is not a whole number, with no traceback; (N9) one cell with two statuses;
#   (N10) a duplicate row; (N11) an unknown kind; (N12) a drifted generated block, a begin marker with no end, and
#   a begin marker with a trailing space; the regenerated block passes.
#
# Usage: bash test/precisionledgercheck.sh   (Python only; no binary needed)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )" || exit 2
GEN="$ROOT/docs/precision_ledger.py"
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

command -v python3 >/dev/null 2>&1 || { echo "precisionledgercheck: python3 required"; exit 2; }
[ -f "$GEN" ] || { echo "precisionledgercheck: no generator at $GEN"; exit 2; }

TMP="$( mktemp -d "${TMPDIR:-/tmp}/precisionledger.XXXXXX" )" || exit 2
trap 'rm -rf "$TMP"' EXIT

# ── (P1) the tree's own ledger ──
out="$( python3 "$GEN" --check 2>&1 )"; rc=$?
rows="$( printf '%s\n' "$out" | sed -n 's/.*rows=\([0-9]*\).*/\1/p' )"
if [ "$rc" = 0 ] && [ "${rows:-0}" -gt 0 ]; then
    ok "(P1) --check passes on the tree (rows=$rows)"
else
    no "(P1) --check rc=$rc rows=${rows:-none}"; printf '%s\n' "$out" | sed 's/^/    | /'
fi

# ── (P2) one table line per row, and the gating cells with no row listed ──
tab="$( python3 "$GEN" )"
lines="$( printf '%s\n' "$tab" | grep -c '^| `' )"
if [ "${rows:-0}" -gt 0 ] && [ "$lines" = "$rows" ] && printf '%s\n' "$tab" | grep -q '^- `defect-shape` format-arity: '; then
    ok "(P2) $lines table lines for $rows rows; unrowed gating cells listed (format-arity among them)"
else
    no "(P2) $lines table lines for ${rows:-?} rows, or no unrowed format-arity line"
fi

# (P2b) review 1080: a cell the tree never gates is not listed as gating. qdkind_coupling.h gates() answers false for every
# coupling row, so `coupling` new-cycle must not appear among the unrowed gating cells (premise: the list is not empty).
unrowed="$( printf '%s\n' "$tab" | sed -n '/^Gating cells with no ledger row/,$p' | grep -c '^- `' )"
if grep -q 'return false;' "$ROOT/src/qdkind_coupling.h" && [ "${unrowed:-0}" -gt 0 ] && ! printf '%s\n' "$tab" | grep -q '^- `coupling` '; then
    ok "(P2b) $unrowed unrowed gating cells listed; coupling (report-only in the tree) is not among them"
else
    no "(P2b) unrowed gating cells=${unrowed:-0}; coupling listed: $( printf '%s\n' "$tab" | grep '^- `coupling` ' | head -2 )"
fi

# ── (P3) PROMOTE ──
if printf '%s\n' "$out" | grep -q '^PROMOTE super-linear/-/py: '; then ok "(P3) super-linear/py is printed as a PROMOTE candidate"
else no "(P3) no PROMOTE line for super-linear/py"; fi

# A scratch tree: the generator, the ledger and the tree files it reads.
mk(){ rm -rf "$TMP/t"; mkdir -p "$TMP/t/docs" "$TMP/t/src" || exit 2
      cp "$GEN" "$ROOT/docs/precision_ledger.tsv" "$ROOT/docs/QUALITY_DELTA_KINDS.md" "$TMP/t/docs/" || exit 2
      cp "$ROOT"/src/looplang_*.h "$ROOT/src/lang.h" "$ROOT/src/langfacts.h" "$TMP/t/src/" || exit 2; }
add(){ printf '%s\n' "$1" | tr '|' '\t' >> "$TMP/t/docs/precision_ledger.tsv"; }
# expect ARM PATTERN: --check must exit 1 and print a FAIL line matching PATTERN, with no traceback.
expect(){ local o; o="$( python3 "$TMP/t/docs/precision_ledger.py" --check 2>&1 )"; local rc=$?
          if [ "$rc" = 1 ] && printf '%s\n' "$o" | grep -q "^FAIL .*$2" && ! printf '%s\n' "$o" | grep -q Traceback; then
              ok "$1: FAIL names it"
          else
              no "$1: rc=$rc, no FAIL line matching /$2/"; printf '%s\n' "$o" | tail -5 | sed 's/^/    | /'
          fi; }
B='blind|2026-12-15'

mk; sed -i.bak 's/\.status = Status::Off/.status = Status::ReportOnly/' "$TMP/t/src/looplang_py.h"
expect "(N1) looplang_py.h flipped to ReportOnly" 'super-linear/-/py: ledger status off, the tree ships report-only'
mk; sed -i.bak 's/\.status = Status::Off/.status = Status::ReportOnly/' "$TMP/t/src/looplang_ts.h"
expect "(N1) looplang_ts.h flipped to ReportOnly" 'super-linear/-/ts: ledger status off, the tree ships report-only'
mk; sed -i.bak 's/\.status = Status::Off/.status = Status::On/' "$TMP/t/src/looplang_py.h"
{ printf '// was: .lang = Lang::Python, .alsoLang = Lang::Python, .status = Status::Off until the bar\n'; cat "$TMP/t/src/looplang_py.h"; } > "$TMP/t/x" && mv "$TMP/t/x" "$TMP/t/src/looplang_py.h"
expect "(N2) flip to On behind a planted comment" 'super-linear/-/py: ledger status off, the tree ships gate'
mk; python3 - "$TMP/t/src/langfacts.h" <<'EOF'
import re, sys
p = sys.argv[1]; s = open(p).read()
s = re.sub(r'(\{\s*\.lang\s*=\s*Lang::Swift)', r'\1, .tangleGate = TangleGate::Minor', s, count=1)
open(p, 'w').write(s)
EOF
expect "(N3) langfacts.h tangleGate=Minor for Swift" 'tangle/-/swift: ledger status gate-unproven, the tree ships minor'
mk; add "nesting||rs|c|0|$B|gate|20|10|2|8|||pass N4|N4"
expect "(N4) a gate cell whose blind row misses the bar" 'nesting/-/rs: status gate, but no blind row meets the bar'
mk; add "nesting||go|c|0|replay|2026-12-15|gate|100|90|10|||||N4"
expect "(N4) a gate cell with only a replay row" 'nesting/-/go: status gate, but no blind row meets the bar'
mk; add "nesting||java|c|0|$B|gate-unproven|19|0|0|19|||pass N5|N5"
expect "(N5) gate-unproven with a 19/19-wrong blind sample" 'nesting/-/java: gates, but its blind row shows it under the bar'
mk; add "params||rs|c|0|$B|gate-unproven|30|20|10||||pass N6|N6"
expect "(N6) a blind row with wrong blank" 'wrong is blank; a blind row needs it'
mk; add "params||go|c|0|$B|gate-unproven|30|20|10|0|||   |N7"
expect "(N7) a blind row with no labels reference" 'names its label file or pass'
mk; add "params||java|c|0|$B|gate-unproven|²|0|0|0|||pass N8|N8"
expect "(N8) labelled=² (not a whole number)" "labelled='²'"
mk; add "complexity||cpp|c|0|$B|off|5|1|1|3|||pass N9|N9"
expect "(N9) one cell with two statuses" 'complexity/-/cpp: one cell, two statuses'
mk; tail -n 1 "$TMP/t/docs/precision_ledger.tsv" >> "$TMP/t/docs/precision_ledger.tsv"
expect "(N10) a duplicate row" 'duplicate of an earlier row'
mk; add "super-liner||py|c|0|$B|off|1|1|0|0|||pass N11|N11"
expect "(N11) an unknown kind" "unknown kind 'super-liner'"

mk; printf 'intro\n<!-- precision-ledger:begin -->\n| stale |\n<!-- precision-ledger:end -->\n' > "$TMP/t/docs/QUALITY_DELTA_KINDS.md.block"
cat "$ROOT/docs/QUALITY_DELTA_KINDS.md" "$TMP/t/docs/QUALITY_DELTA_KINDS.md.block" > "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
expect "(N12) a drifted generated block" 'block differs'
mk; { cat "$ROOT/docs/QUALITY_DELTA_KINDS.md"; printf '<!-- precision-ledger:begin -->\n| stale |\n'; } > "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
expect "(N12) a begin marker with no end" '1 begin and 0 end markers'
mk; { cat "$ROOT/docs/QUALITY_DELTA_KINDS.md"; printf '<!-- precision-ledger:begin --> \n| stale |\n<!-- precision-ledger:end -->\n'; } > "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
expect "(N12) a begin marker with a trailing space" '1 begin and 1 end markers, 0 well-formed'
mk; { cat "$ROOT/docs/QUALITY_DELTA_KINDS.md"; printf '<!-- precision-ledger:begin -->\n'; python3 "$TMP/t/docs/precision_ledger.py"; printf '<!-- precision-ledger:end -->\n'; } > "$TMP/t/x"
mv "$TMP/t/x" "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
out="$( python3 "$TMP/t/docs/precision_ledger.py" --check 2>&1 )"; rc=$?
if [ "$rc" = 0 ] && printf '%s\n' "$out" | grep -q 'blocks=1 '; then ok "(N12) the regenerated block passes (blocks=1)"
else no "(N12) the regenerated block: rc=$rc"; printf '%s\n' "$out" | tail -5 | sed 's/^/    | /'; fi

[ "$fail" = 0 ] && echo "precisionledgercheck: PASS" || echo "precisionledgercheck: FAIL"
exit "$fail"
