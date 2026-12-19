#!/usr/bin/env bash
# naminglenscheck.sh — the identifier-naming lens (naming-* built-in lint rules) fires on planted
# violations, stays SILENT on every near-miss negative, and only ever fires when its needed fact is
# KNOWN (unknown return type ⇒ naming-predicate / naming-setter say nothing). Deterministic output,
# well-formed XML, and G5: the lens exists only under --lint — a flagless run never spells "naming-".
#
# It also guards the WITHDRAWAL of naming-body-mismatch: that rule was measured inverted (it flagged the
# BEST names in the tree — a good abstraction names intent while its body names mechanism, so zero
# name↔body vocabulary overlap is the signature of successful abstraction), so it is gone from the emitted
# rule set. The two fixtures that used to trigger it are KEPT below as the regression guard: if a future
# change re-adds the rule, they fire again and this gate goes red.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FIXTURE="$TMP/fixture"
mkdir -p "$FIXTURE"

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }

# ── fixture: every planted violation is hand-derivable, every near-miss proves a silence ──────────
cat >"$FIXTURE/naming.cpp" <<'CPP'
// planted violations + near-miss negatives for the naming-* lens (test/naminglenscheck.sh)

int computeTotalWeightedAverageScoreValue( int amount )   // naming-wordy: 6 split tokens
{
    return amount + 100;
}

int handle__relay( int amount )                           // naming-underscore: internal consecutive __
{
    return amount + 200;
}

int _Reserved( int amount )                               // naming-underscore: C++ reserved _Capital form
{
    return amount + 300;
}

int fetch_remoteCount( int amount )                       // naming-case: snake_case and camelCase mixed in one name
{
    return amount + 400;
}

bool isValidState( int amount )                           // near-miss: predicate returning bool -> silent
{
    return amount > 0;
}

int isBrokenState( int amount )                           // naming-predicate: is-prefix, known non-bool return
{
    return amount + 500;
}

auto isMysteryState( int amount )                         // near-miss: auto return type is UNKNOWN -> silent
{
    return amount;
}

void setSpeedValue( int amount )                          // near-miss: setter returning void -> silent
{
    static int sink = 0;
    sink = amount;
}

int setLimitValue( int amount )                           // naming-setter: set-prefix, known non-void return
{
    return amount + 600;
}

int receiveBuffer( int amount )                           // naming-confusable pair: edit distance 1 vs receiveBuffed
{
    for( int i = 0; i < 3; ++i )                          // near-miss: idiomatic loop i is a local, not indexed -> silent
    {
        amount += i;
    }
    return amount;
}

int receiveBuffed( int amount )
{
    return amount + 700;
}

int q( int amount )                                       // naming-short: single-letter function name
{
    return amount + 800;
}

int stageAlpha1( int amount )                             // naming-series: stageAlpha1/stageAlpha2 in one scope
{
    return amount + 900;
}

int stageAlpha2( int amount )                             // naming-series sibling
{
    return amount + 901;
}

int orchestrateMigrationWave( int amount )                // WITHDRAWN-rule guard: >=10-line body, zero shared vocabulary -> must stay silent
{
    int total = amount;
    total += 11;
    total += 12;
    total += 13;
    total += 14;
    total += 15;
    total += 16;
    total += 17;
    total += 18;
    total += 19;
    total += 20;
    return total;
}

int accumulateStreamTotals( int amount )                  // long body, "stream" IS shared vocabulary -> silent under the withdrawn rule too
{
    int streamTotal = amount;
    streamTotal += 21;
    streamTotal += 22;
    streamTotal += 23;
    streamTotal += 24;
    streamTotal += 25;
    streamTotal += 26;
    streamTotal += 27;
    streamTotal += 28;
    streamTotal += 29;
    streamTotal += 30;
    return streamTotal;
}
CPP

cat >"$FIXTURE/naming.py" <<'PY'
"""planted violations + near-miss negatives for the naming-* lens (test/naminglenscheck.sh)"""

M = 3

module_capacity = 7

alpha1 = 1
alpha2 = 2

def is_missing_marker(records) -> int:
    return len(records)

def is_present_marker(records) -> bool:
    return bool(records)

def is_untyped_marker(records):
    return records

def set_capacity_level(level) -> int:
    return level

def set_velocity_level(level):
    return level

def totally__spaced(level):
    return level

def weave_cadence_report(rows):          # WITHDRAWN-rule guard: >=10-line body, zero shared vocabulary -> must stay silent
    left = 0
    left += 31
    left += 32
    left += 33
    left += 34
    left += 35
    left += 36
    left += 37
    left += 38
    left += 39
    left += 40
    return left + len(rows)

class Snapshot:
    def __init__(self, level):
        self.level = level
PY

fail=0
ok(){ printf '  PASS  %s\n' "$1" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$1"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$1"; fail=1; }

# ── determinism: two cold runs must be byte-identical, and non-empty (non-vacuity) ────────────────
"$BIN" "$FIXTURE" --lint --no-cache >"$TMP/a" 2>/dev/null
"$BIN" "$FIXTURE" --lint --no-cache >"$TMP/b" 2>/dev/null
[ -s "$TMP/a" ] || { no "lint output is empty — nothing was measured"; exit 1; }
if cmp -s "$TMP/a" "$TMP/b"; then ok "naming lens output is deterministic"; else no "naming lens output is not deterministic"; fi

# ── G5: the lens lives only under --lint — the flagless map never spells a naming- rule ───────────
"$BIN" "$FIXTURE" --no-cache >"$TMP/flagless" 2>/dev/null
if grep -q "naming-" "$TMP/flagless"; then no "flagless run mentions naming- (G5: the lens must be additive)"; else ok "flagless run is untouched by the naming lens"; fi

# ── the withdrawn rule is gone from the SURFACE too — not a tally row, not a legend entry, not a byte ──
if grep -q "naming-body-mismatch" "$TMP/a"; then no "lint output still spells naming-body-mismatch (the withdrawn rule is back)"; else ok "naming-body-mismatch is absent from the lint surface"; fi

# ── the findings themselves: exact owners per rule, exact counts, and every near-miss silent ──────
python3 - "$TMP/a" <<'PY'
import sys
import xml.etree.ElementTree as ET

root = ET.parse(sys.argv[1]).getroot()          # parsing IS the well-formedness assertion

rules = { node.get("name"): node for node in root.findall("rule") }
findings = [ node for node in root.findall("f") if node.get("rule", "").startswith("naming-") ]

# presence guard: assert the rows we are about to count actually exist (a gate must be able to
# observe what it asserts — an absent rule row would make every count-0 check pass for the wrong reason)
expected_rules = [ "naming-short", "naming-wordy", "naming-series", "naming-underscore", "naming-case",
                   "naming-predicate", "naming-setter", "naming-confusable" ]
missing = [ r for r in expected_rules if r not in rules ]
if missing:
    raise SystemExit(f"FAIL missing <rule> tally rows for {missing}")

# WITHDRAWAL guard: naming-body-mismatch was measured INVERTED (it flagged the best abstractions in the
# tree) and has no defensible threshold direction, so it is not an emitted rule at all — no tally row, no
# finding, on a fixture that used to trigger it twice. Re-adding it turns this red.
if "naming-body-mismatch" in rules:
    raise SystemExit("FAIL naming-body-mismatch has a <rule> tally row — the withdrawn rule is back")
resurrected = [ (node.get("in"), node.text) for node in findings if node.get("rule") == "naming-body-mismatch" ]
if resurrected:
    raise SystemExit(f"FAIL naming-body-mismatch emitted findings: {resurrected}")

expected_owners = {
    "naming-short":         { "q", "M" },
    "naming-wordy":         { "computeTotalWeightedAverageScoreValue" },
    "naming-series":        { "stageAlpha1", "stageAlpha2", "alpha1", "alpha2" },
    "naming-underscore":    { "handle__relay", "_Reserved", "totally__spaced" },
    "naming-case":          { "fetch_remoteCount" },
    "naming-predicate":     { "isBrokenState", "is_missing_marker" },
    "naming-setter":        { "setLimitValue", "set_capacity_level" },
    "naming-confusable":    { "receiveBuffed" },
}
for rule, owners in expected_owners.items():
    got = { node.get("in") for node in findings if node.get("rule") == rule }
    if got != owners:
        detail = [ (node.get("in"), node.get("p"), node.text) for node in findings if node.get("rule") == rule ]
        raise SystemExit(f"FAIL {rule}: expected owners {sorted(owners)}, found {detail}")
    stated = int(rules[rule].get("count"))
    actual = sum(1 for node in findings if node.get("rule") == rule)
    if stated != actual:
        raise SystemExit(f"FAIL {rule}: <rule count=\"{stated}\"> disagrees with {actual} emitted rows")
    if rules[rule].get("capped") is not None:
        raise SystemExit(f"FAIL {rule}: capped= on a fixture nowhere near the per-rule budget")

# near-miss negatives: each proves a specific silence (bool-returning predicate, void setter, unknown
# return type, descriptive names, shared body vocabulary, dunder underscores, un-indexed loop local).
# orchestrateMigrationWave / weave_cadence_report are the WITHDRAWN-rule guards: both are ≥10-line bodies
# with zero name↔body vocabulary overlap, i.e. exactly what naming-body-mismatch used to flag — by NAME as
# well as by rule, so a resurrection under a renamed tag is caught too.
never_flagged = [ "isValidState", "isMysteryState", "setSpeedValue", "is_present_marker", "is_untyped_marker",
                  "set_velocity_level", "module_capacity", "accumulateStreamTotals", "__init__", "Snapshot",
                  "orchestrateMigrationWave", "weave_cadence_report" ]
for name in never_flagged:
    hits = [ (node.get("rule"), node.get("p")) for node in findings if node.get("in") == name ]
    if hits:
        raise SystemExit(f"FAIL near-miss {name} was flagged: {hits}")

print("PASS planted violations flagged, every near-miss silent, withdrawn rule stays withdrawn, tallies truthful")
PY
if [ $? -eq 0 ]; then ok "owners + counts + near-miss silences"; else no "owners/counts/near-miss assertions (see FAIL line above)"; fi

# ── MARKER PREFIX: naming-wordy counts WORDS, and a scope/kind marker is not one (2026-11-17) ─────────
# The calibration LIVE arm (test/namingcalibrationcheck.sh) found every naming-wordy fire on a developer's CHOSEN
# spelling was a k constant that gained a unit word (kCMakeCallLines -> kCMakeMaxCallLines): five words plus the k.
# A k + 5-word constant and a C-family g_ + 5-word global must stay silent; the SAME words without a marker, a k
# constant with 6 words, a word that merely starts with k (kindOf…), and a Python g_ name (there g_ opens a real
# word: g_loss is generator loss) must all still fire. Each name is first proven INDEXED, so a silence is never
# the vacuous one of a symbol the lens never saw.
MARK="$TMP/markers"
mkdir -p "$MARK"
cat >"$MARK/markers.cpp" <<'CPP'
constexpr int kPathFromReachMaxNodes = 64;
constexpr int kPathFromReachMaxNodesLimit = 64;
constexpr int pathFromReachMaxNodesLimit = 64;
constexpr int kindOfTotalWeightedScoreValue = 64;
const int g_retryBackoffWindowLimitMs = 5;
CPP
cat >"$MARK/markers.py" <<'PY'
g_generator_loss_running_mean_value = 0
PY
"$BIN" "$MARK" --no-cache >"$TMP/markers.map" 2>/dev/null          # status: the map is the verdict; a refusal indexes nothing and the arm below FAILs
"$BIN" "$MARK" --lint --no-cache >"$TMP/markers.lint" 2>/dev/null  # status: the lint document is the verdict; a refusal fails the parse or the fire arms below
python3 - "$TMP/markers.map" "$TMP/markers.lint" <<'PY'
import sys
import xml.etree.ElementTree as ET

silent = [ "kPathFromReachMaxNodes", "g_retryBackoffWindowLimitMs" ]
fires  = { "kPathFromReachMaxNodesLimit": 6, "pathFromReachMaxNodesLimit": 6, "kindOfTotalWeightedScoreValue": 6,
           "g_generator_loss_running_mean_value": 6 }
indexed = { node.get("n") for node in ET.parse(sys.argv[1]).getroot().iter("s") }
seen = [ name for name in silent + list(fires) if name in indexed ]
if len(seen) != len(silent) + len(fires):
    raise SystemExit(f"FAIL marker arm saw {len(seen)} of {len(silent) + len(fires)} planted names indexed: {sorted((set(silent) | set(fires)) - set(seen))} missing")
wordy = { node.get("in"): node.text for node in ET.parse(sys.argv[2]).getroot().findall("f") if node.get("rule") == "naming-wordy" }
loud = [ name for name in silent if name in wordy ]
if loud:
    raise SystemExit(f"FAIL naming-wordy counted a marker prefix as a word: {[ wordy[name] for name in loud ]}")
for name, words in fires.items():
    if name not in wordy:
        raise SystemExit(f"FAIL naming-wordy is silent on {name} ({words} words)")
    if f"({words} words in one name)" not in wordy[name]:
        raise SystemExit(f"FAIL naming-wordy states the wrong word count for {name}: {wordy[name]}")
print(f"PASS marker arm: {len(seen)} planted names indexed, {len(silent)} marker-prefixed silent, {len(fires)} wordy names fire with the right count")
PY
if [ $? -eq 0 ]; then ok "naming-wordy: a marker prefix is not a word"; else no "naming-wordy marker-prefix arm (see FAIL line above)"; fi

# ── DUNDER PAIRS: two protocol dunders are never a confusable pair (#1064, field report on py2apk) ─────
# `__init__` ~ `__exit__` is edit distance 2, but the language fixes both names: nobody can rename either. A pair where
# BOTH names are __x__ dunders stays silent; a real confusable pair in the same class still fires, and every name is
# first proven INDEXED so the silence is never the vacuous one of a symbol the lens never saw.
# RED-FIRST: on base 24e1fcbc8 the lens reports "__init__ ~ __exit__ (edit distance <=2)" here.
DUN="$TMP/dunder"
mkdir -p "$DUN"
cat >"$DUN/proto.py" <<'PY'
class Resource:
    def __init__(self, path):
        self.path = path

    def __enter__(self):
        return self

    def __exit__(self, kind, value, tb):
        return False

    def receive_buffer(self, amount):
        return amount

    def receive_buffed(self, amount):
        return amount + 1
PY
"$BIN" "$DUN" --no-cache >"$TMP/dunder.map" 2>/dev/null          # status: the map is the verdict; a refusal indexes nothing and the arm below FAILs
"$BIN" "$DUN" --lint --no-cache >"$TMP/dunder.lint" 2>/dev/null  # status: the lint document is the verdict; a refusal fails the parse below
python3 - "$TMP/dunder.map" "$TMP/dunder.lint" <<'PY'
import sys
import xml.etree.ElementTree as ET

names = [ "__init__", "__enter__", "__exit__", "receive_buffer", "receive_buffed" ]
indexed = { node.get("n") for node in ET.parse(sys.argv[1]).getroot().iter("s") }
missing = [ n for n in names if n not in indexed ]
if missing:
    raise SystemExit(f"FAIL dunder arm: planted names not indexed: {missing}")
rows = [ node.text or "" for node in ET.parse(sys.argv[2]).getroot().findall("f") if node.get("rule") == "naming-confusable" ]
dunder = [ r for r in rows if r.startswith("__") ]
if dunder:
    raise SystemExit(f"FAIL naming-confusable flagged a dunder pair: {dunder}")
if not any(r.startswith("receive_buffer ~ receive_buffed") for r in rows):
    raise SystemExit(f"FAIL naming-confusable is silent on the real pair receive_buffer ~ receive_buffed: {rows}")
print(f"PASS dunder arm: {len(names)} names indexed, no dunder pair flagged, the real pair fires ({len(rows)} row(s))")
PY
if [ $? -eq 0 ]; then ok "naming-confusable: two protocol dunders are not a confusable pair"; else no "naming-confusable dunder arm (see FAIL line above)"; fi

# ── DUNDER PAIRS ARE PYTHON'S ONLY (#1064 CR): outside Python a `__x__` name is the author's choice, so a near pair still fires.
# RED-FIRST: on ca85839c5 the exemption ignored the language and "__receive_buffer__ ~ __receive_buffed__" was silent here.
JSD="$TMP/dunderjs"
mkdir -p "$JSD"
cat >"$JSD/res.js" <<'JS'
class Resource {
  __receive_buffer__(amount) { return amount; }
  __receive_buffed__(amount) { return amount + 1; }
}
module.exports = { Resource };
JS
"$BIN" "$JSD" --no-cache >"$TMP/dunderjs.map" 2>/dev/null          # status: the map is the verdict; a refusal indexes nothing and the arm below FAILs
"$BIN" "$JSD" --lint --no-cache >"$TMP/dunderjs.lint" 2>/dev/null  # status: the lint document is the verdict; a refusal fails the parse below
python3 - "$TMP/dunderjs.map" "$TMP/dunderjs.lint" <<'PY'
import sys
import xml.etree.ElementTree as ET

names = [ "__receive_buffer__", "__receive_buffed__" ]
indexed = { node.get("n") for node in ET.parse(sys.argv[1]).getroot().iter("s") }
missing = [ n for n in names if n not in indexed ]
if missing:
    raise SystemExit(f"FAIL js dunder arm: planted names not indexed: {missing}")
rows = [ node.text or "" for node in ET.parse(sys.argv[2]).getroot().findall("f") if node.get("rule") == "naming-confusable" ]
if not any(r.startswith("__receive_buffer__ ~ __receive_buffed__") for r in rows):
    raise SystemExit(f"FAIL naming-confusable is silent on a JavaScript __x__ pair the author chose: {rows}")
print(f"PASS js dunder arm: {len(names)} names indexed, the JavaScript pair fires ({len(rows)} row(s))")
PY
if [ $? -eq 0 ]; then ok "naming-confusable: the dunder exemption is Python's only"; else no "naming-confusable js dunder arm (see FAIL line above)"; fi

exit "$fail"
