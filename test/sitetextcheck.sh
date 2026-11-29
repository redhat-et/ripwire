#!/usr/bin/env bash
# sitetextcheck.sh — SITE-TEXT (2026-11-29): under RW_SITE_TEXT=1 a callers row carries its call-site LINES beside sites_at=,
# and with the switch off the answer is byte-identical to the answer before the feature.
#
# WHAT THIS GUARDS (src/sitetext.h). A callers row prints p= (the caller's definition line) and sites_at="1241 1245" (its
# calls of the target), not what those lines say; MEASURED in the L4 traces, agents then Read the file at that offset.
# ON, the row closes `src_more="N"><![CDATA[TOK: text\nTOK: text]]></s>` instead of "/>":
#   * TOK is the site's own sites_at= token, text the file line minus its line end and leading/trailing blanks (space, tab,
#     CR), every other byte exact (inner tabs included), redacted like a served body;
#   * at most 3 lines a row (K); src_more=N counts the row's sites with no printed line, so lines + N = the row's sites;
#   * a line over 100 B is cut to 100 B (never mid-codepoint) and ends in "…": a printed line longer than 100 B is a cut one.
#
# ARMS (each counts what it saw and FAILs on zero — COMMON_RULES GATE-CONTRACT 7)
#   (P)  premise: the ON answer has caller rows with sites_at= and printed lines; red on a binary without the feature
#   (X)  exact text: every uncut printed line equals the file line under the documented trim, read independently from the
#        fixture bytes; a CRLF file with inner tabs is among them (the CR is gone, the tabs are kept)
#   (T)  truncation: a 140 B line prints its first 100 B + "…"; a 100 B line prints whole; a cut that falls inside a
#        3-byte codepoint backs off to the codepoint boundary
#   (K)  the K cap: a caller with 5 sites prints 3 lines and src_more="2"; on every row lines + src_more = its sites
#   (R)  redaction: a secret-shaped literal on a call line is printed as its redaction marker, never verbatim
#   (O)  OFF: unset and RW_SITE_TEXT=0 are byte-identical to each other, carry no src_more= and no CDATA on an <s> row,
#        equal the ON answer with the text stripped, and differ from ON (an OFF arm that cannot fail proves nothing)
#   (N)  determinism and well-formedness of the ON answer
set -u
BIN="${RIPWIRE_BIN:-${1:-./build/ripwire}}"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; fi
case "$BIN" in /*) ;; *) BIN="$( cd "$( dirname "$BIN" )" && pwd )/$( basename "$BIN" )" ;; esac
export PYTHONDONTWRITEBYTECODE=1
export LC_ALL=C
unset RW_SITE_TEXT

fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
F="$TMP/fx"; mkdir -p "$F/pkg"

# ── fixtures. Python callers of `tgt`, one CRLF file with inner tabs, long lines, a 5-site caller and a secret literal.
python3 - "$F" <<'PY'
import sys, os
F = sys.argv[1]
w = lambda p, b: open(os.path.join(F, p), "wb").write(b)
w("pkg/lib.py", b"def tgt(*a):\n    return a\n")
# CRLF, with a tab INSIDE each call line (between the call and its comment) and tab indentation
w("pkg/crlf.py", b"from pkg.lib import tgt\r\n\r\ndef crlf_one():\r\n\treturn tgt(1)\t# tab inside\r\n\r\ndef crlf_two():\r\n\tx = tgt(2)\t\t+ 1\r\n\treturn x\r\n")
pad140 = "x" * (140 - len("y = tgt('')"))
line140 = "y = tgt('" + pad140 + "')"
assert len(line140) == 140
pad100 = "z" * (100 - len("y = tgt('')"))
line100 = "y = tgt('" + pad100 + "')"
assert len(line100) == 100
# a cut inside a 3-byte codepoint: 99 ASCII bytes then "—" (bytes 100..102), so byte 100 is mid-sequence -> back off to 99
pre = "y = tgt('" ; mid = "q" * (99 - len(pre))
lineutf = pre + mid + "—" + "r" * 20 + "')"
assert len((pre + mid).encode()) == 99
src = ("from pkg.lib import tgt\n\n"
       "def long_one():\n    " + line140 + "\n    return y\n\n"
       "def exact_one():\n    " + line100 + "\n    return y\n\n"
       "def utf_one():\n    " + lineutf + "\n    return y\n\n"
       "def five_calls():\n    tgt(1)\n    tgt(2)\n    tgt(3)\n    tgt(4)\n    tgt(5)\n\n"
       "def secret_one():\n    return tgt('AKIAABCDEFGHIJKLMNOP')\n")
w("pkg/many.py", src.encode())
w("pkg/main.py", b"from pkg.lib import tgt\n\ndef plain_one():\n    return tgt('plain')  \n")
PY

run(){ ( cd "$F" && env "$@" "$BIN" . --no-cache --callers=tgt --legend=compact < /dev/null ); }
run RW_SITE_TEXT=1 > "$TMP/on.xml" 2> "$TMP/on.err"; rcOn=$?
run RW_SITE_TEXT=1 > "$TMP/on2.xml" 2>/dev/null
run > "$TMP/off.xml" 2> "$TMP/off.err"; rcOff=$?
run RW_SITE_TEXT=0 > "$TMP/off0.xml" 2>/dev/null
echo "effective switch: ON arm RW_SITE_TEXT=1 (rc=$rcOn), OFF arms unset and RW_SITE_TEXT=0 (rc=$rcOff)"
[ "$rcOn" = 0 ] || no "ON run exit $rcOn: $(head -c 300 "$TMP/on.err")"
[ "$rcOff" = 0 ] || no "OFF run exit $rcOff: $(head -c 300 "$TMP/off.err")"

python3 - "$F" "$TMP/on.xml" "$TMP/off.xml" "$TMP/off0.xml" "$TMP/on2.xml" <<'PY' > "$TMP/arms.txt"
import sys, re, os
F, on, off, off0, on2 = sys.argv[1], *[open(p, "rb").read() for p in sys.argv[2:]]
out = []
P = lambda ok, msg: out.append(("PASS" if ok else "FAIL") + " " + msg)
ROW = re.compile(rb'<s t="[^"]*" n="([^"]*)" p="([^"]*):(\d+)"([^>]*?)(/>|><!\[CDATA\[(.*?)\]\]></s>)', re.S)
rows = [m for m in ROW.finditer(on)]
withSites = [m for m in rows if b' sites_at="' in m.group(4)]
printedRows = [m for m in rows if m.group(6) is not None]
def lines_of(m): return m.group(6).split(b"\n") if m.group(6) is not None else []
nLines = sum(len(lines_of(m)) for m in rows)
# (P)
P(len(withSites) >= 8, f"P premise: {len(rows)} caller rows, {len(withSites)} with sites_at= (want >= 8), {len(printedRows)} with printed lines")
P(nLines >= 10, f"P premise: {nLines} printed site lines (want >= 10)")
def trim(b): return b.strip(b" \t\r")
def fileline(path, n):
    data = open(os.path.join(F, path.decode()), "rb").read().split(b"\n")
    return data[n - 1]
def tokfile(tok, p):
    if b":" in tok: f, l = tok.rsplit(b":", 1); return f, int(l)
    return p, int(tok)
# (X) exact text, (T) truncation, (K) counts
exact = crlfTab = cut = 0; bad = []
kOk = kRows = 0; fiveSeen = False; cutSeen = {}; secretSeen = False; secretLeak = False
for m in rows:
    name, p, attrs = m.group(1), m.group(2), m.group(4)
    sa = re.search(rb' sites_at="([^"]*)"', attrs); st = re.search(rb' sites_total="(\d+)"', attrs); sm = re.search(rb' src_more="(\d+)"', attrs)
    toks = sa.group(1).split() if sa else []
    total = int(st.group(1)) if st else len(toks)
    more = int(sm.group(1)) if sm else 0
    ls = lines_of(m)
    if toks:
        kRows += 1
        if len(ls) <= 3 and len(ls) + more == total: kOk += 1
        else: bad.append(f"K {name}: {len(ls)} lines + src_more {more} != {total} sites (or > 3 lines)")
    if name == b"five_calls":
        fiveSeen = True
        if not (len(ls) == 3 and more == 2): bad.append(f"K five_calls printed {len(ls)} lines src_more={more}, want 3 / 2")
    for i, l in enumerate(ls):
        tok, sep, text = l.partition(b": ")
        if not sep or tok not in toks: bad.append(f"X {name}: line {l[:60]!r} has no sites_at= token prefix"); continue
        f, n = tokfile(tok, p)
        want = trim(fileline(f, n))
        if b"AKIA" in want:
            secretSeen = True
            if b"AKIAABCDEFGHIJKLMNOP" in text: secretLeak = True
            elif b"[REDACTED:aws-key]" not in text: bad.append(f"R {name}: secret line printed as {text!r}")
            continue
        if len(want) > 100:
            k = 100
            while k > 0 and (want[k] & 0xC0) == 0x80: k -= 1
            if text == want[:k] + "…".encode(): cut += 1; cutSeen[name] = len(text)
            else: bad.append(f"T {name}: cut line {text[:40]!r}..({len(text)} B) != first {k} B + ellipsis")
            continue
        if text == want:
            exact += 1
            if f.endswith(b"crlf.py") and b"\t" in text and b"\r" not in text: crlfTab += 1
        else: bad.append(f"X {name}: {text!r} != file {want!r}")
P(exact >= 7, f"X exact: {exact} uncut printed lines equal the trimmed file line (want >= 7)")
P(crlfTab == 2, f"X CRLF + inner tab: {crlfTab} lines from the CRLF file keep their inner tab and lose the CR (want 2)")
P(cut == 2 and cutSeen.get(b"long_one") == 103 and cutSeen.get(b"utf_one") == 102,
  f"T truncation: {cut} cut lines (want 2: long_one 100 B + ellipsis = 103 B, utf_one backs off to 99 B + ellipsis = 102 B); seen {dict((k.decode(), v) for k, v in cutSeen.items())}")
exactRow = [m for m in rows if m.group(1) == b"exact_one"]
P(len(exactRow) == 1 and lines_of(exactRow[0]) and len(lines_of(exactRow[0])[0].partition(b": ")[2]) == 100,
  "T boundary: the 100 B line prints whole (100 B, no ellipsis)")
P(fiveSeen and kRows >= 8 and kOk == kRows, f"K cap: five_calls seen={fiveSeen}; {kOk} of {kRows} rows hold lines <= 3 and lines + src_more = sites")
P(secretSeen and not secretLeak, f"R redaction: the secret call line seen={secretSeen}, printed verbatim={secretLeak}")
for b in bad[:12]: out.append("FAIL " + b)
# (O)
P(off == off0, f"O OFF unset == RW_SITE_TEXT=0 ({len(off)} B / {len(off0)} B)")
offRows = ROW.findall(off)
P(len(offRows) == len(rows) and all(r[4] == b"/>" for r in offRows) and b"src_more=" not in off,
  f"O OFF rows: {len(offRows)} rows, all close '/>', no src_more= (ON has {len(rows)})")
stripped = re.sub(rb'( src_more="\d+")?(><!\[CDATA\[.*?\]\]></s>|/>)', lambda mm: b"/>", on, flags=re.S)
P(stripped == off, f"O ON minus its text == OFF byte for byte ({len(stripped)} B vs {len(off)} B)")
P(on != off, f"O ON != OFF on the fixture ({len(on)} B vs {len(off)} B; an identical pair means the switch never reached the binary)")
# (N)
P(on == on2, "N ON is deterministic (two runs byte-identical)")
P(b"\n" not in re.sub(rb"<!\[CDATA\[.*?\]\]>", b"", on, flags=re.S).rstrip(b"\n"), "N no newline outside CDATA in the ON answer")
print("\n".join(out))
PY
pyrc=$?
cat "$TMP/arms.txt"
[ "$pyrc" = 0 ] || no "the arm checker exited $pyrc"
grep -q '^PASS' "$TMP/arms.txt" || no "the arm checker printed no PASS line"
grep -q '^FAIL' "$TMP/arms.txt" && fail=1
if command -v xmllint > /dev/null; then
    if xmllint --noout "$TMP/on.xml" 2> "$TMP/xl.err"; then ok "N ON answer is well-formed (xmllint)"; else no "N xmllint: $(head -c 300 "$TMP/xl.err")"; fi
else
    no "N xmllint not found: well-formedness unchecked"
fi
if [ "$fail" = 0 ]; then echo "sitetextcheck: PASS"; exit 0; fi
echo "sitetextcheck: FAIL"; exit 1
