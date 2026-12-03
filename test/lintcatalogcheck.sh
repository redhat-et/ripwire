#!/usr/bin/env bash
# lintcatalogcheck.sh — L7 gate: the built-in --lint rule registry (src/lintcatalog.h, --lint-catalog).
#
#   1) every rule name --lint's own tally emits appears in --lint-catalog, and vice versa (no drift
#      between the registry and the actual built-in rule set).
#   2) every --lint-catalog row has non-empty severity/category/rationale/languages/since.
#   3) every rule name the --lint help lines list (its "built-in AST checks" examples) is a --lint-catalog row, and a
#      family glob (naming-*) matches at least one: the help named "c-cast" for c-style-cast (CHECK-DEFAULTS, audit §3).
#
#   RIPWIRE_BIN=build/ripwire bash test/lintcatalogcheck.sh
#   RIPWIRE_BIN=asan/ripwire  bash test/lintcatalogcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }

# --lint-catalog needs no corpus at all — but the CLI still takes a positional dir, so pass one.
"$BIN" "$ROOT" --lint-catalog >"$TMP/catalog1" 2>/dev/null
"$BIN" "$ROOT" --lint-catalog >"$TMP/catalog2" 2>/dev/null
cmp -s "$TMP/catalog1" "$TMP/catalog2" && ok "--lint-catalog is deterministic (byte-identical run-to-run)" \
    || no "--lint-catalog is NOT deterministic"

# A tiny multi-language corpus (own-repo dir would work too, but this keeps --lint's own run fast and
# guarantees every one of the 39 built-in rows appears in the tally regardless of corpus content — the
# tally is emitted for EVERY declared rule name whether or not the rule ever matches).
"$BIN" "$ROOT/test/lintfix" --lint --no-cache >"$TMP/lintrun" 2>/dev/null
"$BIN" --help=all >"$TMP/help" 2>/dev/null   # status: an empty or failed --help=all lists no rule, and the presence guard below FAILs

python3 - "$TMP/catalog1" "$TMP/lintrun" "$TMP/help" <<'PY'
import sys
import xml.etree.ElementTree as ET

catalogPath, lintPath, helpPath = sys.argv[1], sys.argv[2], sys.argv[3]
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)

catalogRoot = ET.parse(catalogPath).getroot()
catalogRows = catalogRoot.findall("rule")
catalogNames = set(r.get("name") for r in catalogRows)

if catalogRoot.get("rules") == str(len(catalogRows)):
    ok(f"root rules=\"{catalogRoot.get('rules')}\" matches the row count ({len(catalogRows)})")
else:
    no(f"root rules=\"{catalogRoot.get('rules')}\" does not match the row count ({len(catalogRows)})")

# every row has non-empty severity/category/rationale/languages/since
missing = []
for r in catalogRows:
    for attr in ("sev", "cat", "lang", "since"):
        if not (r.get(attr) or "").strip():
            missing.append((r.get("name"), attr))
    if not (r.text or "").strip():
        missing.append((r.get("name"), "rationale"))
if missing:
    no(f"catalog rows missing a required field: {missing[:10]}")
else:
    ok(f"every catalog row ({len(catalogRows)}) has non-empty sev/cat/rationale/lang/since")

# severity is one of the closed set --lint-rules validates (info|warn|error)
badSev = [r.get("name") for r in catalogRows if r.get("sev") not in ("info", "warn", "error")]
if badSev:
    no(f"catalog rows with an invalid sev= (want info|warn|error): {badSev}")
else:
    ok("every catalog row's sev= is info|warn|error")

lintRoot = ET.parse(lintPath).getroot()
builtinNames = set(r.get("name") for r in lintRoot.findall("rule") if r.get("sev") is None)
# LT1: the built-in rules that found nothing are named in the ONE <zero_rules ran= inert=> row, not a count="0" row each
_zr = lintRoot.find("zero_rules")
builtinNames |= set() if _zr is None else {n for k in ("ran", "inert") for n in (_zr.get(k) or "").split(",") if n}

onlyInLint = builtinNames - catalogNames
onlyInCatalog = catalogNames - builtinNames
if onlyInLint:
    no(f"--lint emits rule name(s) with NO --lint-catalog row: {sorted(onlyInLint)}")
else:
    ok("every --lint built-in rule name has a --lint-catalog row")
if onlyInCatalog:
    no(f"--lint-catalog has row(s) --lint's own tally never emits: {sorted(onlyInCatalog)}")
else:
    ok("every --lint-catalog row is a real --lint built-in rule name")

# (3) the --lint help's rule examples: the text after "built-in AST checks:" (the one-line summary) and inside the
# parenthesis after "built-in AST checks (" (the detail line), each comma item's first word, "..." dropped
import re
helpText = open(helpPath, encoding="utf-8", errors="replace").read()
helpLists = re.findall(r"built-in AST checks: ([^\n]*)", helpText) + re.findall(r"built-in AST checks \(([^)]*)\)", helpText)
helpNames = [item.split()[0] for lst in helpLists for item in lst.split(",") if item.strip() and item.split()[0] != "..."]
if len(helpLists) < 2 or len(helpNames) < 4:
    no(f"presence: the --lint help lines name no rule list to check (lists={len(helpLists)}, names={helpNames})")
else:
    unknown = [n for n in helpNames if not (any(c.startswith(n[:-1]) for c in catalogNames) if n.endswith("*") else n in catalogNames)]
    if unknown:
        no(f"the --lint help names rule(s) --lint-catalog does not have: {sorted(set(unknown))}")
    else:
        ok(f"every rule the --lint help names ({len(helpNames)}: {', '.join(sorted(set(helpNames)))}) is a --lint-catalog row or family")

sys.exit(fail)
PY
py_rc=$?
[ "$py_rc" -ne 0 ] && fail=1

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
