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
#   * lines on the first 5 rows of the page that have sites (M); the root's src_rows_more=N counts the later ones;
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
#   (M)  the page cap: 8 caller rows with sites print lines on the first 5 (in row order), the 3 after close "/>", and the
#        root says src_rows_more="3"; a page with 5 such rows carries no src_rows_more=
#   (O)  OFF: unset and RW_SITE_TEXT=0 are byte-identical to each other, carry no src_more= and no CDATA on an <s> row,
#        equal the ON answer with the text stripped, and differ from ON (an OFF arm that cannot fail proves nothing)
#   (S)  hostile lines (tgt4): Latin-1 -> '?' and an inner CR -> space, each with src_scrubbed="1"; a "]]>" round-trips with
#        no src_scrubbed=; a 132 B line of stray continuation bytes is cut at 100 B (not backed off to the ASCII prefix);
#        a redaction marker the cap would split is cut before the marker
#   (D)  --no-redact prints the secret verbatim; a --for answer that builds a callers block is byte-identical ON and OFF,
#        stdout and stderr (the text and its redaction report ride the bare verb only)
#   (B)  with RIPWIRE_BASE_BIN (a binary without the feature) the OFF answers equal it byte for byte; skipped, and said, without
#   (N)  determinism and well-formedness of the ON answer
set -u
BIN="${RIPWIRE_BIN:-${1:-./build/ripwire}}"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; fi
case "$BIN" in /*) ;; *) BIN="$( cd "$( dirname "$BIN" )" && pwd )/$( basename "$BIN" )" ;; esac
export PYTHONDONTWRITEBYTECODE=1
export LC_ALL=C
unset RW_SITE_TEXT

fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
F="$TMP/fx"; mkdir -p "$F/pkg"

# ── fixtures. Python callers of `tgt`, one CRLF file with inner tabs, long lines, a 5-site caller and a secret literal.
python3 - "$F" <<'PY'
import sys, os
F = sys.argv[1]
w = lambda p, b: open(os.path.join(F, p), "wb").write(b)
w("pkg/lib.py", b"def tgt(*a):\n    return a\n\ndef tgt2(*a):\n    return a\n\ndef tgt3(*a):\n    return a\n")
# (M): 8 callers of tgt3, one per file, each with one site
for i in range(8):
    w(f"pkg/cap{i}.py", f"from pkg.lib import tgt3\n\ndef cap_{i}():\n    return tgt3({i})\n".encode())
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
       "")
w("pkg/many.py", src.encode())
# tgt2: the K cap, redaction and a trailing-blank line
w("pkg/main.py", b"from pkg.lib import tgt2\n\ndef plain_one():\n    return tgt2('plain')  \n\n"
  b"def five_calls():\n    tgt2(1)\n    tgt2(2)\n    tgt2(3)\n    tgt2(4)\n    tgt2(5)\n\n"
  b"def secret_one():\n    return tgt2('AKIAABCDEFGHIJKLMNOP')\n")
# tgt4: hostile bytes (S)
w("pkg/hostile.py", b"from pkg.lib import tgt4\n\n"
  b"def latin_one():\n    return tgt4('caf\xe9')\n\n"
  b"def cr_one():\n    return tgt4(1) ;\r x = 2\n\n"
  b"def cdata_one():\n    return tgt4(']]>')\n\n"
  b"def latlong_one():\n    return tgt4('" + b"\xa9" * 120 + b"')\n\n"
  b"def redcut_one():\n    return tgt4('" + b"a" * 74 + b" AKIAABCDEFGHIJKLMNOP')\n")
open(os.path.join(F, "pkg/lib.py"), "ab").write(b"\ndef tgt4(*a):\n    return a\n")
PY

# One document per switch: the three callers answers concatenated (tgt, tgt2, tgt3), each run checked for its exit status.
run(){ for t in tgt tgt2 tgt3; do ( cd "$F" && env "$@" "$BIN" . --no-cache --callers=$t --legend=compact < /dev/null ) || echo "RUNFAIL $t rc=$?" >&2; done; }
run RW_SITE_TEXT=1 > "$TMP/on.xml" 2> "$TMP/on.err"
run RW_SITE_TEXT=1 > "$TMP/on2.xml" 2> "$TMP/on2.err"
run > "$TMP/off.xml" 2> "$TMP/off.err"
run RW_SITE_TEXT=0 > "$TMP/off0.xml" 2> "$TMP/off0.err"
( cd "$F" && RW_SITE_TEXT=1 "$BIN" . --no-cache --callers=tgt3 --legend=compact < /dev/null ) > "$TMP/cap.xml" 2>/dev/null || no "the tgt3 ON run failed"   # status: the subshell exit is the `|| no` test
( cd "$F" && RW_SITE_TEXT=1 "$BIN" . --no-cache --callers=tgt --legend=compact < /dev/null ) > "$TMP/five.xml" 2>/dev/null || no "the tgt ON run failed"   # status: the subshell exit is the `|| no` test
( cd "$F" && RW_SITE_TEXT=1 "$BIN" . --no-cache --callers=tgt2 --legend=compact < /dev/null ) > "$TMP/two.xml" 2>/dev/null || no "the tgt2 ON run failed"   # status: the subshell exit is the `|| no` test
echo "effective switch: ON arm RW_SITE_TEXT=1, OFF arms unset and RW_SITE_TEXT=0"
for e in on on2 off off0; do grep -q RUNFAIL "$TMP/$e.err" && no "a $e run failed: $(grep RUNFAIL "$TMP/$e.err" | head -3)"; done

# (S) hostile lines, (D) --no-redact and the --for path, (B) the base binary
one(){ ( cd "$F" && env "$@" < /dev/null ) || echo "RUNFAIL $* rc=$?" >&2; }
one RW_SITE_TEXT=1 "$BIN" . --no-cache --callers=tgt4 --legend=compact > "$TMP/s4.xml" 2> "$TMP/s4.err"
one "$BIN" . --no-cache --callers=tgt4 --legend=compact > "$TMP/s4off.xml" 2> "$TMP/s4off.err"
one RW_SITE_TEXT=1 "$BIN" . --no-cache --callers=tgt2 --no-redact --legend=compact > "$TMP/nored.xml" 2> "$TMP/nored.err"
one RW_SITE_TEXT=1 "$BIN" . --no-cache --for='Who calls `tgt2`?' > "$TMP/for-on.xml" 2> "$TMP/for-on.err"
one "$BIN" . --no-cache --for='Who calls `tgt2`?' > "$TMP/for-off.xml" 2> "$TMP/for-off.err"
for e in s4 s4off nored for-on for-off; do grep -q RUNFAIL "$TMP/$e.err" && no "the $e run failed: $(grep RUNFAIL "$TMP/$e.err" | head -2)"; done
python3 - "$TMP" <<'PY' > "$TMP/arms2.txt"
import sys, re, os
T = sys.argv[1]; rd = lambda n: open(os.path.join(T, n), "rb").read()
out = []; P = lambda ok, msg: out.append(("PASS" if ok else "FAIL") + " " + msg)
ROW = re.compile(rb'<s t="[^"]*" n="([^"]*)" p="[^"]*"([^>]*?)(/>|><!\[CDATA\[(.*?)\]\]></s>)', re.S)
s4 = {m.group(1): m for m in ROW.finditer(rd("s4.xml"))}
txt = lambda m: m.group(4).replace(b"]]]]><![CDATA[>", b"]]>").partition(b": ")[2] if m and m.group(4) is not None else None
scr = lambda m: m is not None and b' src_scrubbed="1"' in m.group(2)
P(len(s4) == 5 and all(m.group(4) is not None for m in s4.values()), f"S premise: {len(s4)} tgt4 rows, all printing a line (want 5)")
l = s4.get(b"latin_one"); P(txt(l) == b"return tgt4('caf?')" and scr(l), f"S Latin-1 byte -> '?' with src_scrubbed=1: {txt(l)!r} scrubbed={scr(l)}")
c = s4.get(b"cr_one"); P(txt(c) == b"return tgt4(1) ;  x = 2" and scr(c) and b"\r" not in (c.group(4) if c else b"\r"), f"S inner CR -> space with src_scrubbed=1: {txt(c)!r} scrubbed={scr(c)}")
d = s4.get(b"cdata_one"); P(txt(d) == b"return tgt4(']]>')" and not scr(d), f"S ']]>' round-trips, no src_scrubbed=: {txt(d)!r} scrubbed={scr(d)}")
g = s4.get(b"latlong_one"); gt = txt(g) or b""
P(gt.endswith("\u2026".encode()) and gt[:-3] == b"return tgt4('" + b"?" * 87 and scr(g), f"S stray continuation bytes cut at 100 B, not backed off: {len(gt[:-3]) if gt else None} B before the ellipsis (want 100)")
r = s4.get(b"redcut_one"); rt = txt(r) or b""
# the redactor prints a key as its kept prefix + "…" + "[REDACTED:aws-key]"; the marker starts at byte 95, so the 100 B cap falls inside it
P(rt == b"return tgt4('" + b"a" * 74 + b" AKIA" + "\u2026".encode() * 2 and b"AKIAABCDEFGHIJKLMNOP" not in rd("s4.xml") and b"[REDAC" not in rt,
  f"S a redaction marker the cap would split is cut before it (no partial marker, no secret): {rt[-14:]!r}")
off4 = rd("s4off.xml")
strip = lambda b: re.sub(rb' src_rows_more="\d+"', b"", re.sub(rb'( src_more="\d+")?( src_scrubbed="1")?(><!\[CDATA\[.*?\]\]></s>|/>)', b"/>", b, flags=re.S))
P(strip(rd("s4.xml")) == off4 and off4 != rd("s4.xml"), "S ON minus its text == OFF on the hostile answer, and differs from it")
nr = rd("nored.xml"); P(b"AKIAABCDEFGHIJKLMNOP" in nr and b"[REDACTED" not in nr, "D --no-redact prints the secret line verbatim")
fo, ff = rd("for-on.xml"), rd("for-off.xml")
P(len(fo) > 0 and fo == ff and rd("for-on.err") == rd("for-off.err") and b"<callers" in fo and b"sites_at=" in fo,
  f"D --for builds a callers block ({fo.count(b'<callers')}) and is byte-identical ON/OFF on stdout ({len(fo)} B) and stderr")
print("\n".join(out))
PY
cat "$TMP/arms2.txt"; grep -q '^PASS' "$TMP/arms2.txt" || no "the (S)/(D) checker printed no PASS line"; grep -q '^FAIL' "$TMP/arms2.txt" && fail=1
if [ -n "${RIPWIRE_BASE_BIN:-}" ] && [ -x "$RIPWIRE_BASE_BIN" ]; then
    ( for t in tgt tgt2 tgt3; do ( cd "$F" && "$RIPWIRE_BASE_BIN" . --no-cache --callers=$t --legend=compact < /dev/null ) || echo "RUNFAIL base $t"; done ) > "$TMP/base.xml" 2> "$TMP/base.err"
    if ! grep -q RUNFAIL "$TMP/base.xml" && cmp -s "$TMP/base.xml" "$TMP/off.xml"; then ok "B OFF == RIPWIRE_BASE_BIN byte for byte ($(wc -c < "$TMP/off.xml") B)"; else no "B OFF differs from RIPWIRE_BASE_BIN (or it failed)"; fi
else
    echo "  SKIP  B no RIPWIRE_BASE_BIN: OFF vs a binary without the feature is checked by fire321 + md5 instead"
fi

python3 - "$F" "$TMP/on.xml" "$TMP/off.xml" "$TMP/off0.xml" "$TMP/on2.xml" "$TMP/cap.xml" "$TMP/five.xml" <<'PY' > "$TMP/arms.txt"
import sys, re, os
F, on, off, off0, on2, cap, five = sys.argv[1], *[open(p, "rb").read() for p in sys.argv[2:]]
out = []
P = lambda ok, msg: out.append(("PASS" if ok else "FAIL") + " " + msg)
ROW = re.compile(rb'<s t="[^"]*" n="([^"]*)" p="([^"]*):(\d+)"([^>]*?)(/>|><!\[CDATA\[(.*?)\]\]></s>)', re.S)
rows = [m for m in ROW.finditer(on)]
withSites = [m for m in rows if b' sites_at="' in m.group(4)]
printedRows = [m for m in rows if m.group(6) is not None]
def lines_of(m): return m.group(6).split(b"\n") if m.group(6) is not None else []
nLines = sum(len(lines_of(m)) for m in rows)
# (P)
P(len(withSites) >= 16, f"P premise: {len(rows)} caller rows, {len(withSites)} with sites_at= (want >= 16), {len(printedRows)} with printed lines")
P(nLines >= 15, f"P premise: {nLines} printed site lines (want >= 15)")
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
    if toks and (ls or more):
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
P(exact >= 12, f"X exact: {exact} uncut printed lines equal the trimmed file line (want >= 12)")
P(crlfTab == 2, f"X CRLF + inner tab: {crlfTab} lines from the CRLF file keep their inner tab and lose the CR (want 2)")
P(cut == 2 and cutSeen.get(b"long_one") == 103 and cutSeen.get(b"utf_one") == 102,
  f"T truncation: {cut} cut lines (want 2: long_one 100 B + ellipsis = 103 B, utf_one backs off to 99 B + ellipsis = 102 B); seen {dict((k.decode(), v) for k, v in cutSeen.items())}")
exactRow = [m for m in rows if m.group(1) == b"exact_one"]
P(len(exactRow) == 1 and lines_of(exactRow[0]) and len(lines_of(exactRow[0])[0].partition(b": ")[2]) == 100,
  "T boundary: the 100 B line prints whole (100 B, no ellipsis)")
P(fiveSeen and kRows >= 13 and kOk == kRows, f"K cap: five_calls seen={fiveSeen}; {kOk} of {kRows} rows hold lines <= 3 and lines + src_more = sites")
P(secretSeen and not secretLeak, f"R redaction: the secret call line seen={secretSeen}, printed verbatim={secretLeak}")
for b in bad[:12]: out.append("FAIL " + b)
# (M) the page cap, on the tgt3 answer alone: rows in document order
crow = list(ROW.finditer(cap))
withT = [m.group(6) is not None for m in crow if b' sites_at="' in m.group(4)]
rm = re.search(rb'<callers [^>]*? src_rows_more="(\d+)"', cap)
P(len(withT) == 8 and withT == [True] * 5 + [False] * 3 and rm is not None and rm.group(1) == b"3",
  f"M page cap: {len(withT)} rows with sites, text on {withT.count(True)} (want the first 5 of 8), root src_rows_more={rm.group(1).decode() if rm else None} (want 3)")
P(b"src_rows_more=" not in five and len([m for m in ROW.finditer(five) if m.group(6) is not None]) == 5,
  "M a 5-row page: every row prints and the root carries no src_rows_more=")
# (O)
P(off == off0, f"O OFF unset == RW_SITE_TEXT=0 ({len(off)} B / {len(off0)} B)")
offRows = ROW.findall(off)
P(len(offRows) == len(rows) and all(r[4] == b"/>" for r in offRows) and b"src_more=" not in off and b"src_rows_more=" not in off,
  f"O OFF rows: {len(offRows)} rows, all close '/>', no src_more= or src_rows_more= (ON has {len(rows)})")
stripped = re.sub(rb' src_rows_more="\d+"', b"", re.sub(rb'( src_more="\d+")?(><!\[CDATA\[.*?\]\]></s>|/>)', lambda mm: b"/>", on, flags=re.S))
P(stripped == off, f"O ON minus its text == OFF byte for byte ({len(stripped)} B vs {len(off)} B)")
P(on != off, f"O ON != OFF on the fixture ({len(on)} B vs {len(off)} B; an identical pair means the switch never reached the binary)")
# (N)
P(on == on2, "N ON is deterministic (two runs byte-identical)")
two = open(os.path.join(os.path.dirname(sys.argv[2]), "two.xml"), "rb").read()
P(all(b"\n" not in re.sub(rb"<!\[CDATA\[.*?\]\]>", b"", d, flags=re.S).rstrip(b"\n") for d in (five, two, cap)) and b"\n" in b"".join(re.findall(rb"<!\[CDATA\[.*?\]\]>", two, flags=re.S)),
  "N no newline outside CDATA in the three ON answers (and the multi-line CDATA of tgt2 holds one)")
print("\n".join(out))
PY
pyrc=$?
cat "$TMP/arms.txt"
[ "$pyrc" = 0 ] || no "the arm checker exited $pyrc"
grep -q '^PASS' "$TMP/arms.txt" || no "the arm checker printed no PASS line"
grep -q '^FAIL' "$TMP/arms.txt" && fail=1
if command -v xmllint > /dev/null; then
    for x in five two cap s4; do
        if xmllint --noout "$TMP/$x.xml" 2> "$TMP/xl.err"; then ok "N ON answer $x is well-formed (xmllint)"; else no "N xmllint $x: $(head -c 300 "$TMP/xl.err")"; fi
    done
else
    no "N xmllint not found: well-formedness unchecked"
fi
if [ "$fail" = 0 ]; then echo "sitetextcheck: PASS"; exit 0; fi
echo "sitetextcheck: FAIL"; exit 1
