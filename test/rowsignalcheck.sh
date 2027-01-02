#!/usr/bin/env bash
# rowsignalcheck.sh — the ROW-SIGNAL SLOT SWAP on the routed --for lens (src/forrowsignal.h applyRowSignalSwap).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the pass off, RIPWIRE_ROWSIGNAL=0, which is the pre-change behavior; [G] arms
# are negatives that must hold either way):
#
#   TRIGGER  a conceptual --for task of 120 characters or more whose top 10 rows hold a class/struct/interface row, a data row,
#            or a function row of a file ranked 3rd or lower whose name has no query word, while a function row ranked 11th to
#            50th in one of the top 3 files has a query word in its name.
#   WHAT     the two trade places: the taker enters the top 10 (below the rows that kept their slots), the yielder moves just
#            below the slots; the header note says how many slots changed hands.
#   NOT      a short task (byte-identical); classes=0 leaves class rows alone; the rows in the window are only permuted.
#
# Arms (fixture created at runtime in a temp dir):
#   A1 [P] the class row ParquetWriter leaves the top 10 and write_table (rank 11 off) enters it
#   A2 [P] the --for header carries the "[row signal: 1 top-10 slot" note
#   B1 [G] the leading 14 candidate ids are the same SET with the pass on and off (a permutation, nothing invented or dropped)
#   B2 [G] RIPWIRE_ROWSIGNAL with classes=0 is byte-identical to the pass off here (the class row is the only yielder)
#   C1 [G] a task under 120 characters is byte-identical with the pass on and off
#   C2 [G] a malformed RIPWIRE_ROWSIGNAL (a word, a seventh field) is reported on stderr and runs the built-in values
#   N1 [G] a class row the task NAMES (backticked `ParquetWriter`, the index's only symbol of that name) never yields: at or above
#          its pass-off rank, no "[row signal:" note (PR #1038 review S1; RIPWIRE_CLASSROWS=0 isolates this pass)
#   N2 [G] a DATA row the task names (backticked `PARQUET_COLUMN_LIMIT`, the only symbol of that name) still yields to a function
#          taker: in the top 10 off, past it on (classes=0, so it is the only yielder; ga-black-12: the task named the constant
#          STANDALONE_COMMENT and the grammar symbol async_stmt, and the edit landed in the function is_stub_suite)
#   K1 [G] keepFirst=1: a taker whose file first appears past the slots may not jump another file's first row; the file order
#          equals the pass-off order (CodeRabbit forrowsignal.h:200; premise: without keepFirst the same fixture does swap)
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/rowsignalcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/rowsignalcheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_ROWSIGNAL
# STAGE 2 (src/forstage2.h, on by default for a routed task of 200+ bytes) runs after this pass and re-picks the head from the top files'
# functions; N2's task-named data row left the window for that reason alone (RIPWIRE_STAGE2=0: rank 7 off, 11 on, as pinned). This gate
# pins the row-signal pass, so stage 2 is held off here, as classrowscheck and forltrrerankcheck hold it off.
export RIPWIRE_STAGE2=0
# THE LEARNED FIRST PASS (src/forltr.h; the pooled table is the compiled default since 2026-12-18) runs before this pass and lifts N2's
# task-named data row to r=1 with the pass off: the pass still makes it yield (1 -> 4 on), but one taker cannot carry a rank-1 row past a
# 10-slot window, so N2's out-of-the-window premise needs the order this pass was written against. Held off as stage 2 is (under it, and
# under the previous table bench/ltr/model.json alike: rank 7 off, 11 on, as pinned).
export RIPWIRE_LTR=0
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" rowsignalcheck   # a binary that cannot run fails every arm: stop before them
echo "rowsignalcheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX"
{
    echo 'class ParquetWriter:'
    echo '    """Writes a parquet table: columns, appends and the final flush of the parquet writer."""'
    for m in write_columns append_column flush_writer write_table rewrite_file save_table column_writer parquet_flush \
             write_parquet_file append_parquet_column writer_close column_append_inplace write_column_group parquet_table_save; do
        printf '    def %s(self, table, column=None):\n        """Parquet writer step: %s."""\n        return table\n' "$m" "${m//_/ }"
    done
    printf '\nPARQUET_WRITER_VERSION = 2\nPARQUET_COLUMN_LIMIT = 64\n'
} > "$FIX/parquet_writer.py"
printf 'def read_table(path):\n    """Read a table back."""\n    return path\n' > "$FIX/reader.py"

Q="When the parquet writer saves a multi column table it rewrites the whole parquet file for every column; the append column step should write columns in place and the writer should flush once."
SHORT="parquet writer append column flush"
cands(){ "$BIN" "$FIX" --for="$1" --format=candidates --top-k=14 --no-cache 2>/dev/null | grep -o '<cand [^>]*>' | sed 's/.* id="\([^"]*\)".*/\1/'; }
rankof(){ grep -n -x -F "$2" <<<"$1" | head -1 | cut -d: -f1; }

# The fixture's only yielder is a class row; the [P] arms arm the class-row variant explicitly (classes=1, which is also the
# built-in default since round 3) so they keep pinning it whatever the default. DEF is the built-in default.
CLS1="3,3,50,1,0,120"
ON="$( RIPWIRE_ROWSIGNAL=$CLS1 cands "$Q" )"
DEF="$( cands "$Q" )"
OFF="$( RIPWIRE_ROWSIGNAL=0 cands "$Q" )"
cls="parquet_writer.py::ParquetWriter::ParquetWriter"; wt="parquet_writer.py::ParquetWriter::write_table"
rc_on="$( rankof "$ON" "$cls" )"; rc_off="$( rankof "$OFF" "$cls" )"; rw_on="$( rankof "$ON" "$wt" )"; rw_off="$( rankof "$OFF" "$wt" )"
if [ -n "$rc_off" ] && [ "$rc_off" -le 10 ] && [ -n "$rw_off" ] && [ "$rw_off" -gt 10 ] && [ -n "$rc_on" ] && [ "$rc_on" -gt 10 ] && [ -n "$rw_on" ] && [ "$rw_on" -le 10 ]; then
    ok "A1 class row $rc_off -> $rc_on, write_table $rw_off -> $rw_on"
else
    no "A1 class row off=$rc_off on=$rc_on, write_table off=$rw_off on=$rw_on (want class <=10 -> >10, write_table >10 -> <=10)"
fi
NOTE_ON="$( RIPWIRE_ROWSIGNAL=$CLS1 "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null | grep -c '\[row signal: 1 top-10 slot' )"
NOTE_OFF="$( RIPWIRE_ROWSIGNAL=0 "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null | grep -c '\[row signal:' )"
if [ "$NOTE_ON" -ge 1 ] && [ "$NOTE_OFF" -eq 0 ]; then ok "A2 note on, absent off"; else no "A2 note on=$NOTE_ON off=$NOTE_OFF"; fi

if [ "$( sort <<<"$ON" )" = "$( sort <<<"$OFF" )" ] && [ -n "$ON" ]; then ok "B1 the window is permuted, not changed"; else no "B1 candidate id sets differ"; fi
NOCLS="$( RIPWIRE_ROWSIGNAL=3,3,50,0,0,120 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=14 --no-cache 2>/dev/null )"
OFFB="$( RIPWIRE_ROWSIGNAL=0 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=14 --no-cache 2>/dev/null )"
if [ -n "$NOCLS" ] && [ "$NOCLS" = "$OFFB" ]; then ok "B2 classes=0 leaves the class row"; else no "B2 classes=0 moved something"; fi

S_ON="$( "$BIN" "$FIX" --for="$SHORT" --no-cache 2>/dev/null )"; S_OFF="$( RIPWIRE_ROWSIGNAL=0 "$BIN" "$FIX" --for="$SHORT" --no-cache 2>/dev/null )"
if [ -n "$S_ON" ] && [ "$S_ON" = "$S_OFF" ]; then ok "C1 short task byte-identical"; else no "C1 short task differs"; fi
ERR="$( RIPWIRE_ROWSIGNAL=banana "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=14 --no-cache 2>&1 >/dev/null )"
BAD="$( RIPWIRE_ROWSIGNAL=banana cands "$Q" )"
ERR7="$( RIPWIRE_ROWSIGNAL=3,3,50,1,0,120,7 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=14 --no-cache 2>&1 >/dev/null )"
grep -q "RIPWIRE_ROWSIGNAL is set but malformed" <<<"$ERR" && grep -q "RIPWIRE_ROWSIGNAL is set but malformed" <<<"$ERR7" && [ "$BAD" = "$DEF" ] \
    && ok "C2 malformed knob (word, seven fields) reported, built-ins used" || no "C2 malformed knob: stderr/ranking wrong"

QN="${Q/When the parquet writer saves/When the \`ParquetWriter\` saves}"
[ "$QN" != "$Q" ] || no "N1 fixture: the named task was not built"
nOff="$( RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=0 cands "$QN" )"; nOn="$( RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=$CLS1 cands "$QN" )"
npOff="$( rankof "$nOff" "$cls" )"; npOn="$( rankof "$nOn" "$cls" )"
nNote="$( RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=$CLS1 "$BIN" "$FIX" --for="$QN" --no-cache 2>/dev/null | grep -c '\[row signal:' )"
if [ -n "$npOff" ] && [ "$npOff" -le 10 ] && [ -n "$npOn" ] && [ "$npOn" -le "$npOff" ] && [ "$nNote" -eq 0 ]; then
    ok "N1 a task-named class row keeps its slot: rank $npOff off, $npOn on, no row-signal note"
else
    no "N1 a task-named class row yielded: rank '${npOff:-absent}' off (want <=10), '${npOn:-absent}' on (want <= off), notes=$nNote (want 0)"
fi

QD="${Q/for every column;/for every column past \`PARQUET_COLUMN_LIMIT\`;}"
[ "$QD" != "$Q" ] || no "N2 fixture: the named-data task was not built"
lim="PARQUET_COLUMN_LIMIT"
dOff="$( RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=0 cands "$QD" )"; dOn="$( RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=3,3,50,0,0,120 cands "$QD" )"
dpOff="$( rankof "$dOff" "$lim" )"; dpOn="$( rankof "$dOn" "$lim" )"
if [ -n "$dpOff" ] && [ "$dpOff" -le 10 ] && [ -n "$dpOn" ] && [ "$dpOn" -gt 10 ] && [ "$( sort <<<"$dOn" )" = "$( sort <<<"$dOff" )" ]; then
    ok "N2 a task-named data row still yields to a function taker: rank $dpOff off, $dpOn on"
else
    no "N2 a task-named data row: rank '${dpOff:-absent}' off (want <=10), '${dpOn:-absent}' on (want >10, window permuted)"
fi

KFX="$TMP/keep"; mkdir -p "$KFX"
for n in 1 2 3 4 5 6 7 8 9 10; do printf 'def alpha_%s(x):\n    """Writer flush of buffered rows when the stream closes early; the final flush writes data before exit."""\n    return x\n\n' "$n"; done > "$KFX/a_mod.py"
printf 'def beta_one(x):\n    """Writer buffered rows when the stream closes."""\n    return x\n' > "$KFX/b_mod.py"
printf 'def flush_gamma(x):\n    """Rows."""\n    return x\n' > "$KFX/c_mod.py"
KQ="The writer flush drops buffered rows when the stream closes early, so the final flush loses data; buffered rows must be written before the stream closes and the writer exits cleanly."
kfiles(){ RIPWIRE_CLASSROWS=0 RIPWIRE_ROWSIGNAL=$1 "$BIN" "$KFX" --for="$KQ" --format=candidates --top-k=14 --no-cache 2>/dev/null | grep -o '<cand [^>]*>' | sed 's/.* p="\([^"]*\)".*/\1/' | awk '!seen[$0]++' | tr '\n' ' '; }
kOff="$( kfiles 0 )"; kNoKeep="$( kfiles 1,3,50,1,0,120 )"; kKeep="$( kfiles 1,3,50,1,1,120 )"
if [ -n "$kOff" ] && [ "$kNoKeep" != "$kOff" ]; then ok "K1 premise: without keepFirst the taker reorders files ([$kOff] -> [$kNoKeep])"; else no "K1 premise: the fixture's taker does not reorder files without keepFirst ([$kOff] vs [$kNoKeep]) — the arm proves nothing"; fi
if [ -n "$kKeep" ] && [ "$kKeep" = "$kOff" ]; then ok "K1 keepFirst=1 keeps the pass-off file order [$kKeep]"; else no "K1 keepFirst=1 changed the file order: [$kOff] -> [$kKeep]"; fi

A="$( "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"; B="$( "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
if [ -n "$A" ] && [ "$A" = "$B" ]; then ok "X1 deterministic"; else no "X1 two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout - <<<"$A" 2>/dev/null; then ok "X2 well-formed"; else no "X2 xmllint rejects the answer"; fi
fi
[ "$fail" -eq 0 ] && echo "rowsignalcheck: ALL PASS" || echo "rowsignalcheck: FAIL"
exit "$fail"
