#!/usr/bin/env bash
# printfpinsplitcheck.sh — the per-entry help pin in test/printf_parity.manifest keeps the byte fence AND merges.
#
# WHY: test/printffmtparitycheck.sh pinned `help` (--help) and `help_all` (--help=all) as ONE stdout hash each,
# so every PR that added or edited any flag's help moved the same two manifest lines, and any two such PRs
# conflicted on them (about 12 open PRs at once on 2026-11-30; S1, S5, #866 and S3/S6 all hit it in one day,
# each rebase forcing a re-pin). Those two labels are now pinned per catalog entry by test/lib/helpsplit.py:
# a parent line `help RC split ERRHASH` and one `help@KEY PREV SHA256` line per entry. This gate proves the
# split kept the fence's purpose (a conversion that moves a help byte FAILs) and earned its reason to exist
# (two PRs editing different flags merge without a manifest conflict).
#
#   (P) PREMISE — the committed manifest pins at least 150 entries per help tier and the live binary's output
#       splits into at least 150 per tier. Fewer means the row structure was lost and the pin degraded toward
#       one whole-output line, the conflict this gate exists to prevent.
#   (R) RECONSTRUCTION — the chunks helpsplit cuts, concatenated in order with `cat`, are byte-identical to the
#       output (both tiers, plus a synthetic text with every edge the splitter has: no trailing newline, an
#       opening continuation line, a duplicate key, a non-UTF-8 byte, CRLF). This is what makes the per-entry
#       hashes cover every byte: there is no byte outside a chunk.
#   (C) CONVERSION — a wrapper binary that moves ONE byte inside one entry's continuation line must turn the
#       parity gate red, naming that entry and only that entry; a wrapper that swaps two entries' order must
#       turn it red on order alone; the pass-through wrapper must stay green (the control: the wrapper itself
#       moves nothing).
#   (M) MERGE — in a scratch repo holding the real manifest, branch A re-pins with a flag added in the first
#       section and branch B with a different flag added in the last; `git merge-tree --write-tree` must be
#       clean, and the merged manifest must pass the parity gate against a binary carrying BOTH flags.
#
# Usage: bash test/printfpinsplitcheck.sh [BIN]      (BIN defaults to $RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
GATE="$ROOT/test/printffmtparitycheck.sh"
SPLIT="$ROOT/test/lib/helpsplit.py"
MANIFEST="$ROOT/test/printf_parity.manifest"
MIN_ENTRIES=150
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "printfpinsplitcheck: no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" printfpinsplitcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "printfpinsplitcheck: python3 is required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

"$BIN" --help >"$TMP/help.txt" 2>/dev/null; rcHelp=$?
"$BIN" --help=all >"$TMP/help_all.txt" 2>/dev/null; rcAll=$?
[ "$rcHelp" = 0 ] && [ -s "$TMP/help.txt" ] || no "(setup) --help exited $rcHelp or printed nothing"
[ "$rcAll" = 0 ] && [ -s "$TMP/help_all.txt" ] || no "(setup) --help=all exited $rcAll or printed nothing"

# ── (P) premise ─────────────────────────────────────────────────────────────────────────────────────────
for tier in help help_all; do
    pinned="$( grep -c "^$tier@" "$MANIFEST" )"
    if [ "$pinned" -ge "$MIN_ENTRIES" ]; then ok "(P) manifest pins $pinned $tier@ entries (>= $MIN_ENTRIES)"
    else no "(P) manifest pins $pinned $tier@ entries, fewer than $MIN_ENTRIES — the per-entry pin is missing or degraded"; fi
    if [ -f "$SPLIT" ]; then
        live="$( python3 "$SPLIT" split "$tier" "$TMP/$tier.txt" | grep -c "^$tier@" )"
    else
        live=0
    fi
    if [ "$live" -ge "$MIN_ENTRIES" ]; then ok "(P) live $tier output splits into $live entries (>= $MIN_ENTRIES)"
    else no "(P) live $tier output splits into $live entries, fewer than $MIN_ENTRIES (test/lib/helpsplit.py present: $( [ -f "$SPLIT" ] && echo yes || echo no ))"; fi
done

# ── (R) reconstruction ─────────────────────────────────────────────────────────────────────────────────
# synthetic edges: opens on a continuation line; duplicate key (--dup twice); CRLF row; a non-UTF-8 byte
# (\377) inside a key; a column-0 paragraph; and no trailing newline at the very end.
printf '        opens on a continuation line\n    --dup=N   one\n    --dup=M   two\r\n      deeper\n\n  a section \342\200\224 tail\n    --b\377ad   x\n\nprose at col 0\nmore prose' >"$TMP/edge.txt"
for f in help help_all edge; do
    if [ ! -f "$SPLIT" ]; then no "(R) $f: test/lib/helpsplit.py is missing — nothing splits the help tiers"; continue; fi
    d="$TMP/chunks_$f"; mkdir -p "$d"
    if ! python3 "$SPLIT" chunks "$TMP/$f.txt" "$d" >"$TMP/chunks_$f.log" 2>&1; then
        no "(R) $f: helpsplit chunks exited non-zero: $( head -2 "$TMP/chunks_$f.log" | tr '\n' ' ' )"; continue
    fi
    n="$( find "$d" -name '[0-9]*' -type f | wc -l | tr -d ' ' )"
    nk="$( wc -l <"$d/keys" | tr -d ' ' )"
    dupKeys="$( LC_ALL=C sort "$d/keys" | uniq -d | head -3 | tr '\n' ' ' )"
    ( cd "$d" && find . -name '[0-9]*' -type f | LC_ALL=C sort | xargs cat ) >"$TMP/rebuilt_$f.txt"
    if [ "$n" -lt 2 ]; then no "(R) $f: split into $n chunk(s) — the arm would be vacuous"
    elif [ "$n" != "$nk" ]; then no "(R) $f: $n chunks but $nk keys"
    elif [ -n "$dupKeys" ]; then no "(R) $f: duplicate keys: $dupKeys"
    elif ! cmp -s "$TMP/$f.txt" "$TMP/rebuilt_$f.txt"; then no "(R) $f: the $n chunks concatenated differ from the output ($( cmp "$TMP/$f.txt" "$TMP/rebuilt_$f.txt" 2>&1 | head -1 ))"
    else ok "(R) $f: $n chunks, unique keys, cat of the chunks == the output ($( wc -c <"$TMP/$f.txt" | tr -d ' ' ) bytes)"; fi
done
if [ -f "$TMP/chunks_edge/keys" ]; then
    for k in '~head' '--dup' '--dup#2' 'section:a-section' '~prose-at-col-0'; do
        grep -qxF -- "$k" "$TMP/chunks_edge/keys" || no "(R) edge: expected key $k not cut — the splitter's key rule moved"
    done
fi

# ── wrapper binaries: the real binary, with --help / --help=all stdout passed through one awk program ───
mkWrap(){   # $1 name, $2 awk program applied to the help tiers' stdout
    printf '%s\n' "$2" >"$TMP/$1.awk"
    cat >"$TMP/$1" <<EOF
#!/usr/bin/env bash
out="\$( mktemp )"; "$BIN" "\$@" >"\$out"; rc=\$?
case "\$*" in --help|--help=all) awk -f "$TMP/$1.awk" "\$out";; *) cat "\$out";; esac
rm -f "\$out"; exit \$rc
EOF
    chmod +x "$TMP/$1"
}
mkWrap passthru '{ print }'
# one byte inside --top-k's FIRST CONTINUATION line ("default 200" -> "default 201"); --help has no
# continuation line for it, so only help_all@--top-k may move
mkWrap onebyte '/^    --top-k/ { inK = 1; print; next }
/^    [^ ]/ { inK = 0 }
inK && !done && /default 200/ { sub( /default 200/, "default 201" ); done = 1 }
{ print }'
# the one-line <dir> row moved below --top-k's whole entry: every chunk keeps its bytes, only order moves
mkWrap reorder '/^    <dir> / { held = $0; next }
held != "" && /^    --no-inventory/ { print held; held = "" }
{ print }'
ALPHA='    --parity-probe-alpha       a flag the (M) arm adds in the first section'
ZULU='    --zulu-parity-probe        a flag the (M) arm adds in the last section'
mkWrap addA "/^    --no-inventory/ { print \"$ALPHA\" } { print }"
mkWrap addZ "/^    -h, --help/ { print \"$ZULU\" } { print }"
mkWrap addAZ "/^    --no-inventory/ { print \"$ALPHA\" } /^    -h, --help/ { print \"$ZULU\" } { print }"

runGate(){   # $1 wrapper, $2 manifest, $3 labels; output in $TMP/gate.out, rc returned. Always a COMPARE run: an
             # UPDATE_GOLDEN=1 inherited from `UPDATE_GOLDEN=1 test/regression.sh` would re-pin the committed manifest.
    UPDATE_GOLDEN=0 PRINTF_PARITY_LABELS="$3" PRINTF_PARITY_MANIFEST="$2" RIPWIRE_BIN="$TMP/$1" bash "$GATE" >"$TMP/gate.out" 2>&1
}

# ── (C) a moved byte FAILs and names the entry ────────────────────────────────────────────────────────
runGate passthru "$MANIFEST" "help help_all"; rc=$?
if [ "$rc" = 0 ]; then ok "(C) control: the pass-through wrapper keeps help + help_all green"
else no "(C) control: the pass-through wrapper turned the gate red (rc=$rc): $( grep FAIL "$TMP/gate.out" | head -2 | tr '\n' ' ' )"; fi
runGate onebyte "$MANIFEST" "help help_all"; rc=$?
fails="$( grep -c 'FAIL  ' "$TMP/gate.out" )"
if [ "$rc" != 0 ] && grep -q 'FAIL  help_all@--top-k: entry bytes changed' "$TMP/gate.out" && [ "$fails" = 1 ]; then
    ok "(C) one moved byte in --top-k's help_all entry: rc=$rc, exactly one FAIL, naming help_all@--top-k"
else
    no "(C) one moved byte: rc=$rc, $fails FAIL line(s), want rc!=0 and exactly 'FAIL  help_all@--top-k: entry bytes changed': $( grep FAIL "$TMP/gate.out" | head -3 | tr '\n' ' ' )"
fi
runGate reorder "$MANIFEST" "help_all"; rc=$?
if [ "$rc" != 0 ] && grep -q 'FAIL  help_all@<dir>: entry order changed' "$TMP/gate.out" && ! grep -q 'entry bytes changed' "$TMP/gate.out"; then
    ok "(C) two entries swapped, no byte changed: rc=$rc, FAIL on order, naming help_all@<dir>"
else
    no "(C) reorder: rc=$rc, want a red naming help_all@<dir> order and no bytes FAIL: $( grep FAIL "$TMP/gate.out" | head -3 | tr '\n' ' ' )"
fi

# ── (M) two branches add different flags: git merges the manifest cleanly, and the merge is the right pin ─
R="$TMP/repo"; mkdir -p "$R/test"
g(){ git -C "$R" -c user.name=gate -c user.email=gate@example.invalid -c commit.gpgsign=false "$@"; }
cp "$MANIFEST" "$R/test/printf_parity.manifest"
g init -q -b base . && g add -A && g commit -qm base
repinOn(){   # $1 branch, $2 wrapper
    g checkout -q -b "$1" base \
      && UPDATE_GOLDEN=1 PRINTF_PARITY_LABELS="help help_all" PRINTF_PARITY_MANIFEST="$R/test/printf_parity.manifest" \
         RIPWIRE_BIN="$TMP/$2" bash "$GATE" >"$TMP/repin_$1.out" 2>&1 \
      && g commit -qam "$1 re-pins"
}
if ! repinOn lane-a addA || ! repinOn lane-z addZ; then
    no "(M) setup: a branch re-pin failed: $( tail -3 "$TMP"/repin_lane-*.out | tr '\n' ' ' )"
else
    movedA="$( grep -o 'moved={[^}]*}' "$TMP/repin_lane-a.out" )"
    movedZ="$( grep -o 'moved={[^}]*}' "$TMP/repin_lane-z.out" )"
    case "$movedA $movedZ" in
        *help@--parity-probe-alpha*help_all@--parity-probe-alpha*help@--zulu-parity-probe*help_all@--zulu-parity-probe*)
            ok "(M) UPDATE_GOLDEN names what moved — lane-a $movedA; lane-z $movedZ" ;;
        *) no "(M) UPDATE_GOLDEN did not name the added entries: lane-a '$movedA' lane-z '$movedZ'" ;;
    esac
    tree="$( g merge-tree --write-tree lane-a lane-z 2>&1 )"; mrc=$?
    if [ "$mrc" != 0 ]; then
        no "(M) git merge-tree lane-a lane-z conflicted (rc=$mrc): $( printf '%s' "$tree" | sed -n '2,6p' | tr '\n' ' ' )"
    else
        tree="$( printf '%s' "$tree" | head -1 )"
        g show "$tree:test/printf_parity.manifest" >"$TMP/merged.manifest"
        if runGate addAZ "$TMP/merged.manifest" "help help_all"; then
            ok "(M) git merge-tree is clean and the merged manifest passes against a binary carrying both flags"
        else
            no "(M) merge was clean but the merged manifest is not the right pin: $( grep FAIL "$TMP/gate.out" | head -3 | tr '\n' ' ' )"
        fi
        if runGate addA "$TMP/merged.manifest" "help_all"; then
            no "(M) control: the merged manifest passed a binary with only ONE of the two flags — the arm cannot see a missing entry"
        else
            ok "(M) control: the merged manifest reds on a binary missing the zulu flag ($( grep -c 'FAIL  ' "$TMP/gate.out" ) FAIL)"
        fi
    fi
fi

if [ "$fail" = 0 ]; then echo "ALL PASS — the per-entry help pin keeps the byte fence and merges cleanly"
else echo "printfpinsplitcheck: FAIL — see above"; fi
exit "$fail"
