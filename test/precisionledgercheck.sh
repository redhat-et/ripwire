#!/usr/bin/env bash
# precisionledgercheck.sh -- docs/precision_ledger.tsv and its drift gate (docs/precision_ledger.py --check).
#
# WHY THIS GATE EXISTS. Each --quality-delta cell (kind, facet, language) earns its gate with labelled evidence.
# Without one record, every lane invented its own PREREG format and the "which language gates what" table went
# stale. The ledger holds the counts. --check fails when the ledger and the tree disagree (a super-linear table
# flipped without a ledger row, or the reverse), when a cell gates under its bar, or when a generated table block
# has drifted.
#
# Arms (each negative counts the FAIL lines it saw and fails on zero):
#   (P1) the tree's ledger passes --check and holds rows.
#   (P2) the generator prints one table line per ledger row, plus a header and a rule line.
#   (N1) a super-linear table status flipped in the source (Off -> ReportOnly) without a ledger edit: FAIL.
#   (N2) a cell marked `gate` whose blind row misses the bar (n=20, 8 wrong): FAIL.
#   (N3) a malformed row (valuable + minor + wrong > labelled): FAIL.
#   (N4) a generated block in docs/QUALITY_DELTA_KINDS.md that differs from the generator: FAIL; the same block
#        regenerated passes.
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

# ── (P2) one table line per row ──
lines="$( python3 "$GEN" | wc -l | tr -d ' ' )"
if [ "${rows:-0}" -gt 0 ] && [ "$lines" = "$(( rows + 2 ))" ]; then
    ok "(P2) the generated table has $lines lines for $rows rows"
else
    no "(P2) the generated table has $lines lines for ${rows:-?} rows (want rows + 2)"
fi

# A scratch tree: the generator, the ledger and the files it binds to.
mk(){ rm -rf "$TMP/t"; mkdir -p "$TMP/t/docs" "$TMP/t/src" || exit 2
      cp "$GEN" "$ROOT/docs/precision_ledger.tsv" "$TMP/t/docs/" || exit 2
      cp "$ROOT"/src/looplang_*.h "$TMP/t/src/" || exit 2; }
fails(){ python3 "$TMP/t/docs/precision_ledger.py" --check 2>&1 | grep -c '^FAIL' ; }

# ── (N1) the source flips a status the ledger does not ──
mk
sed -i.bak 's/\.status = Status::Off/.status = Status::ReportOnly/' "$TMP/t/src/looplang_py.h" && rm -f "$TMP/t/src/looplang_py.h.bak"
n="$( fails )"
if [ "${n:-0}" -gt 0 ]; then ok "(N1) a flipped looplang_py.h status without a ledger edit: $n FAIL line(s)"
else no "(N1) a flipped looplang_py.h status passed --check (0 FAIL lines)"; fi

# ── (N2) a gate under its bar ──
mk
printf 'complexity\t\tpy\tfixture-corpus\t0000000\tblind\t2026-12-15\tgate\t20\t10\t2\t8\t\t\tN2 arm\n' >> "$TMP/t/docs/precision_ledger.tsv"
n="$( fails )"
if [ "${n:-0}" -gt 0 ]; then ok "(N2) a gate cell whose blind row misses the bar: $n FAIL line(s)"
else no "(N2) a gate cell under its bar passed --check (0 FAIL lines)"; fi

# ── (N3) a malformed row ──
mk
printf 'complexity\t\tpy\tfixture-corpus\t0000000\treplay\t2026-12-15\tgate-unproven\t3\t3\t3\t\t\t\tN3 arm\n' >> "$TMP/t/docs/precision_ledger.tsv"
n="$( fails )"
if [ "${n:-0}" -gt 0 ]; then ok "(N3) counts over labelled: $n FAIL line(s)"
else no "(N3) a row with counts over labelled passed --check (0 FAIL lines)"; fi

# ── (N4) a drifted generated block, then the same block regenerated ──
mk
{ printf 'intro\n<!-- precision-ledger:begin -->\n| stale |\n<!-- precision-ledger:end -->\n'; } > "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
n="$( fails )"
if [ "${n:-0}" -gt 0 ]; then ok "(N4) a drifted generated block: $n FAIL line(s)"
else no "(N4) a drifted generated block passed --check (0 FAIL lines)"; fi
{ printf 'intro\n<!-- precision-ledger:begin -->\n'; python3 "$TMP/t/docs/precision_ledger.py"; printf '<!-- precision-ledger:end -->\n'; } > "$TMP/t/docs/QUALITY_DELTA_KINDS.md"
out="$( python3 "$TMP/t/docs/precision_ledger.py" --check 2>&1 )"; rc=$?
if [ "$rc" = 0 ] && printf '%s\n' "$out" | grep -q 'blocks=1 '; then ok "(N4) the regenerated block passes (blocks=1)"
else no "(N4) the regenerated block: rc=$rc"; printf '%s\n' "$out" | sed 's/^/    | /'; fi

[ "$fail" = 0 ] && echo "precisionledgercheck: PASS" || echo "precisionledgercheck: FAIL"
exit "$fail"
