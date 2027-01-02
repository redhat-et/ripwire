#!/usr/bin/env python3
"""tanglelangmatrix.py — the two table-shaped arms of test/tanglelangcheck.sh.

  tanglelangmatrix.py matrix METRICS.xml QD.xml
      The precision / recall matrix: language x arm over the fixtures of test/lib/tanglelangfixtures.py. Each cell is judged
      from --metrics (and the tangle rows of --quality-delta) and compared with EXPECT below:
        g    the arm must be green
        N    a known gap that step N of the tangle coverage plan closes: the arm must be RED (its premise holding). Green is a
             FAIL too: the change that closes the gap marks the cell g in the same commit, so the table never lags the walk.
             The steps: 1 switch / match / when / case arms; 2 if / else-if chains (arm field, clause kinds, Kotlin's wrapper,
             Bash case nesting); 3 the statement clock for bare call steps (Lua); 4 Swift and Kotlin block
             bodies; 5 PHP and Ruby steering; 6 GDScript steering, Dart block bodies (its steering is read, #873); 7 Bash steering; 8 Elixir and Clojure keyword forms; 9 Zig steering and block
             bodies (no lane yet: Zig was indexed after the plan).
        Np   the known gap is the arm's own premise (the shape is not measured as nesting there yet): the premise must fail
        -    not applicable (the language has no such construct, or no mutable local)
      An arm counts what it saw: a fixture function missing from --metrics, or a premise at zero on a g / N cell, is a FAIL.

  tanglelangmatrix.py wide METRICS.xml
      A condition's reads are all kept: a call of 70 arguments in an `if` steers on a local that is its FIRST argument
      (wideFirst steer=1) as it does on its last (wideLast, the control), and so does the first of 65 operands of an `and`
      chain (andFirst). Counts the languages it judged.

  tanglelangmatrix.py scope METRICS.xml
      A block closes the locals declared in it: scopeFar (a second `count` declared, used and closed inside the first pocket)
      still scores the OUTER count's crossing, tangle=2.0, in every language of SCOPED.

  tanglelangmatrix.py variants METRICS.xml QD.xml
      Dispatch shapes beyond a language's first switch (tanglelangfixtures.py VARIANTS: Go's type switch and select, Ruby's
      case / in): dispatchSwitch's six short arms under that construct score 0 and print no row. Premise per function: nest>=4
      and deep>0. Counts the functions it judged and FAILS when one is missing.

  tanglelangmatrix.py table REPO_ROOT
      Every node kind a src/tanglelang.h row lists is a symbol of that language's vendored grammar
      (third_party/deps/<grammar>/src/parser.c ts_symbol_names): a misspelt or borrowed kind reads nothing, silently.

  tanglelangmatrix.py minor REPO_ROOT
      Prints the Minor languages of src/tanglelang.h, one `Lang<TAB>reason` per line: the gate's own list of them.

  tanglelangmatrix.py drift REPO_ROOT
      src/tanglelang.h is the one list of the Minor languages and of the languages whose steering locals are read. Every prose
      copy must name the same set: the --quality-delta help (src/verbs_quality.h), the steer= legend row (src/compactlegend.h)
      and the unreleased changelog fragment, while it exists.
"""
import html
import os
import re
import sys

BAR = 6.0
ARMS = ["P", "PS", "N1", "N2", "N3", "S", "X"]
ARM_NAMES = {
    "P": "tangled rows at or over the bar", "PS": "tangled why= names steer 1 and a cross local",
    "N1": "dispatchIf scores 0", "N2": "dispatchSwitch scores 0", "N3": "pockets scores 0 (block cap)",
    "S": "steer pair (far 1, near none)", "X": "cross pair (far 2.0, near 0)",
}
# lang: P PS N1 N2 N3 S X — pinned 2026-12-15 on the rows that replaced the global kind list (that change moved no cell).
# Lua's real state: no false row. Its dispatchIf and pockets rate 0 through the block cap and its cross pair is right; its two
# red cells are an UNDER-count (the statement clock skips a bare call, so a far read is not seen as far). It is Minor in the
# table without a measured false gate, and is the first language to return to gating once step 3 lands.
EXPECT = """
Cpp         g g g g  g g g
C           g g g g  g g g
ObjC        g g g g  g g g
Python      g g g g  g g g
TypeScript  g g g g  g g g
JavaScript  g g g g  g g g
Go          g g g g  g g g
Rust        g g g g  g g g
Java        g g g g  g g g
CSharp      g g g g  g g g
Lua         g g g -  g g g
Kotlin      g 4 2 g  4 g 4
Swift       g 4 2 g  4 g 4
Dart        g 6 g g  6 g 6
Php         g 5 2 g  5 5 5
Ruby        g 5 2 g  5 5 5
Bash        g 7 2 2p 7 7 7
GDScript    g 6 2 g  6 6 6
Elixir      g - 8 8  8 - -
Clojure     g - 8 8  8 - -
Zig         g 9 2 g  9 9 9
"""


def metrics_of(path):
    """{lang: {fn: attrs}} from --metrics (the fixture's directory is its language)."""
    text = open(path, encoding="utf-8").read()
    out = {}
    for f in re.finditer(r'<f p="(\w+)/[^"]*"[^>]*>(.*?)</f>', text, re.S):
        fns = out.setdefault(f.group(1), {})
        for s in re.finditer(r"<s ([^>]*)>", f.group(2)):
            a = dict(re.findall(r'(\w+)="([^"]*)"', s.group(1)))
            fns[re.sub(r"/\d+$", "", html.unescape(a.get("n", "")).split("::")[-1])] = a
    return out


def rows_of(path):
    """{(lang, fn): why} for the tangle rows of --quality-delta."""
    text = open(path, encoding="utf-8").read()
    out = {}
    for m in re.finditer(r'<r kind="tangle"([^>]*?)/?>', text):
        a = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        fn = re.sub(r"/\d+$", "", html.unescape(a.get("sym", "")).split("::")[-1])
        out[(a.get("p", "").split("/")[0], fn)] = html.unescape(a.get("why", ""))
    return out


def num(a, key):
    return float(a.get(key, "0") or "0")


def judge(arm, fns, rows, lang):
    """(premise holds, verdict green, what was seen) for one cell; premise None = a fixture function is missing."""
    def fn(name):
        return fns.get(name)

    def quiet(name):
        return num(fn(name), "tangle") == 0.0 and (lang, name) not in rows

    if arm in ("P", "PS"):
        a = fn("tangled")
        if a is None:
            return None, False, "no tangled in --metrics"
        why = rows.get((lang, "tangled"), "")
        seen = f'tangle={a.get("tangle", "0")} why="{why}"'
        if arm == "P":
            return True, num(a, "tangle") >= BAR and "nest " in why and "deep " in why, seen
        return num(a, "tangle") >= BAR, "steer 1" in why and re.search(r"cross [1-9]", why) is not None, seen
    if arm in ("N1", "N2", "N3"):
        name = {"N1": "dispatchIf", "N2": "dispatchSwitch", "N3": "pockets"}[arm]
        a = fn(name)
        if a is None:
            return None, False, f"no {name} in --metrics"
        seen = f'nest={a.get("nest", "0")} deep={a.get("deep", "0")} tangle={a.get("tangle", "0")} row={"yes" if (lang, name) in rows else "no"}'
        premise = num(a, "deep") > 0 and (arm == "N3" or num(a, "nest") >= 4)
        return premise, quiet(name), seen
    far, near = ("steerFar", "steerNear") if arm == "S" else ("crossFar", "crossNear")
    a, b = fn(far), fn(near)
    if a is None or b is None:
        return None, False, f"no {far} / {near} in --metrics"
    if arm == "S":
        seen = f'far steer={a.get("steer", "0")} near steer={b.get("steer", "0")} loc={a.get("loc", "0")}/{b.get("loc", "0")}'
        return num(a, "loc") > 50 and num(b, "loc") > 50, num(a, "steer") == 1 and num(b, "steer") == 0, seen
    seen = f'far tangle={a.get("tangle", "0")} near tangle={b.get("tangle", "0")} deep={a.get("deep", "0")}/{b.get("deep", "0")}'
    return num(a, "deep") > 0 and num(b, "deep") > 0, num(a, "tangle") == 2.0 and num(b, "tangle") == 0.0, seen


def judge_cell(want, premise, ok, where, seen):
    """One cell against its mark: (what the table prints, "green" / "xfail" / "fail", the failure text or the step number)."""
    if premise is None:
        return "?", "fail", f"{where}: {seen}"
    if want == "g":
        if premise and ok:
            return "g", "green", ""
        return "RED", "fail", f"{where}: want green, {'red' if premise else 'premise failed'}: {seen}"
    step, by_premise = want.rstrip("p"), want.endswith("p")
    if (not premise) if by_premise else (premise and not ok):
        return want, "xfail", step
    if premise and ok:
        return "GRN", "fail", f"{where}: marked expected-red (step {step}) and is GREEN now: mark the cell g: {seen}"
    return "?", "fail", f"{where}: marked expected-red (step {step}), but its premise {'holds' if premise else 'failed'}: {seen}"


def judge_row(lang, cells, fns, rows, tally):
    """One language's cells, as printed; counts go to tally (green, xfail, na, fails, steps)."""
    shown = []
    for arm, want in zip(ARMS, cells):
        if want == "-":
            tally["na"] += 1
            shown.append("-")
            continue
        premise, ok, seen = judge(arm, fns, rows, lang)
        text, kind, detail = judge_cell(want, premise, ok, f"{lang} {arm} ({ARM_NAMES[arm]})", seen)
        shown.append(text)
        if kind == "fail":
            tally["fails"].append(detail)
        else:
            tally[kind] += 1
        if kind == "xfail":
            tally["steps"][detail] = tally["steps"].get(detail, 0) + 1
    return shown


def matrix(metrics_path, qd_path):
    metrics, rows = metrics_of(metrics_path), rows_of(qd_path)
    tally = {"green": 0, "xfail": 0, "na": 0, "fails": [], "steps": {}}
    clean = []   # languages with no negative (false-row) cell red
    expect = [line.split() for line in EXPECT.strip().splitlines()]
    print("  " + "lang".ljust(11) + " ".join(a.ljust(3) for a in ARMS))
    for lang, *cells in expect:
        shown = judge_row(lang, cells, metrics.get(lang, {}), rows, tally)
        print("  " + lang.ljust(11) + " ".join(c.ljust(3) for c in shown))
        if all(c in ("g", "-") for c in shown[2:5] + shown[6:7]):
            clean.append(lang)
    fails = tally["fails"]
    smali = metrics.get("Smali", {})
    smali_scored = [n for n, a in smali.items() if num(a, "tangle") > 0 or num(a, "nest") > 0]
    if not smali or smali_scored:
        fails.append(f"Smali (status Off): want its fixture indexed with no nest= and no tangle=, saw {len(smali)} symbols, scored: {smali_scored}")
    judged = tally["green"] + tally["xfail"]
    if judged == 0:
        fails.append("the matrix judged no cell")
    for f in fails:
        print("  FAIL  (x) " + f)
    if not fails:
        by_step = ", ".join(f"step {k}: {v}" for k, v in sorted(tally["steps"].items()))
        print(f"  PASS  (x) matrix: {judged} cells judged in {len(expect)} languages: {tally['green']} green, {tally['xfail']} expected-red ({by_step}), "
              f"{tally['na']} not applicable; Smali reads no nesting ({len(smali)} symbols)")
        print(f"        no false row (N1 N2 N3 X all green): {' '.join(clean)}")
    return 1 if fails else 0


VARIANT_FNS = ("dispatchTypeSwitch", "dispatchSelect", "dispatchCaseIn")   # tanglelangfixtures.py VARIANTS


def variants(metrics_path, qd_path):
    fns, rows = metrics_of(metrics_path).get("Variants", {}), rows_of(qd_path)
    fails, green = [], 0
    for name in VARIANT_FNS:
        a = fns.get(name)
        if a is None:
            fails.append(f"{name}: not in --metrics")
            continue
        row = ("Variants", name) in rows
        seen = f'nest={a.get("nest", "0")} deep={a.get("deep", "0")} tangle={a.get("tangle", "0")} row={"yes" if row else "no"}'
        if not (num(a, "nest") >= 4 and num(a, "deep") > 0):
            fails.append(f"{name}: PREMISE (nest>=4, deep>0) fails: {seen}")
        elif num(a, "tangle") != 0.0 or row:
            fails.append(f"{name}: want tangle 0 and no row, saw {seen}")
        else:
            green += 1
    for f in fails:
        print("  FAIL  (v) " + f)
    if not fails:
        print(f"  PASS  (v) variants: {green} of {len(VARIANT_FNS)} dispatch shapes (Go type switch, Go select, Ruby case/in) score 0, no row")
    return 1 if fails else 0


WIDE = ("Cpp", "Python", "TypeScript", "Go", "Java", "Kotlin")   # tanglelangfixtures.py WIDE


def wide(metrics_path):
    metrics = metrics_of(metrics_path)
    fails, judged = [], 0
    for lang in WIDE:
        first, last, chain = (metrics.get(lang, {}).get(n) for n in ("wideFirst", "wideLast", "andFirst"))
        if first is None or last is None or chain is None or num(first, "loc") <= 50 or num(chain, "loc") <= 50:
            fails.append(f"{lang}: wideFirst / wideLast / andFirst missing from --metrics, or not over 50 lines")
            continue
        judged += 1
        if num(last, "steer") != 1:
            fails.append(f"{lang}: the control wideLast has steer={last.get('steer', '0')} (want 1): the fixture does not steer at all")
        elif num(first, "steer") != 1:
            fails.append(f"{lang}: wideFirst steer={first.get('steer', '0')} (want 1): the flag is argument 1 of 70 and its read was dropped")
        elif num(chain, "steer") != 1:
            fails.append(f"{lang}: andFirst steer={chain.get('steer', '0')} (want 1): the flag is operand 1 of 65 and its read was dropped")
    for f in fails:
        print("  FAIL  (w) " + f)
    if not fails:
        print(f"  PASS  (w) wide condition: a 70-argument call steers on its first argument as on its last, and a 65-operand chain on its first operand, in {judged} of {len(WIDE)} languages")
    return 1 if fails or judged == 0 else 0


SCOPED = ("Cpp", "C", "ObjC", "TypeScript", "JavaScript", "Java", "CSharp", "Go", "Rust", "Kotlin")   # tanglelangfixtures.py SCOPED


def scope(metrics_path):
    metrics = metrics_of(metrics_path)
    fails, judged = [], 0
    for lang in SCOPED:
        a = metrics.get(lang, {}).get("scopeFar")
        if a is None or num(a, "deep") <= 0:
            fails.append(f"{lang}: scopeFar missing from --metrics, or no deep line measured")
            continue
        judged += 1
        want = "2.0" if lang != "Kotlin" else None   # Kotlin has no block cap yet (matrix cell X, step 4): its inner scope is judged by its steer arms
        if want is not None and a.get("tangle", "0") != want:
            fails.append(f"{lang}: scopeFar tangle={a.get('tangle', '0')} (want {want}): the inner block's `count` did not close with its block")
    for f in fails:
        print("  FAIL  (s) " + f)
    if not fails:
        print(f"  PASS  (s) scope: a local declared in an inner block closes with it; the outer one still crosses (tangle=2.0), in {judged - 1} languages (Kotlin: no cap yet)")
    return 1 if fails or judged == 0 else 0


# Lang (the row's enumerator) -> the vendored grammar directories its files parse with (ingest_crawl.h kLangExts)
GRAMMARS = {
    "Cpp": ["cpp", "cuda"], "C": ["c"], "ObjC": ["objc"], "Python": ["python"], "TypeScript": ["ts_typescript/typescript", "ts_typescript/tsx"],
    "JavaScript": ["javascript"], "Go": ["go"], "Rust": ["rust"], "Swift": ["swift"], "Bash": ["bash"], "Java": ["java"], "Ruby": ["ruby"],
    "CSharp": ["csharp"], "Php": ["php/php"], "Lua": ["lua"], "Elixir": ["elixir"], "Dart": ["dart"], "Kotlin": ["kotlin"],
    "GDScript": ["gdscript"], "Clojure": ["clojure"], "Smali": ["smali"], "Markdown": ["markdown"], "Json": ["json"], "Toml": ["toml"],
    "Yaml": ["yaml"], "Proto": ["proto"], "Zig": ["zig"], "Unknown": [],
}


def symbols_of(parser_c):
    """The NAMED, VISIBLE node kinds of a grammar: what the walk can meet as a named node. An anonymous keyword token (Kotlin's
    `when`, Swift's `switch`) and a hidden rule share the name table and are no such kind."""
    text = open(parser_c, encoding="utf-8", errors="replace").read()
    names = re.search(r"ts_symbol_names\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    meta = re.search(r"ts_symbol_metadata\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    if not names or not meta:
        return set()
    name_of = dict(re.findall(r'\[(\w+)\]\s*=\s*"((?:[^"\\]|\\.)*)"', names.group(1)))
    named = set()
    for sym, body in re.findall(r"\[(\w+)\]\s*=\s*\{(.*?)\}", meta.group(1), re.S):
        if re.search(r"\.visible\s*=\s*true", body) and re.search(r"\.named\s*=\s*true", body) and sym in name_of:
            named.add(name_of[sym])
    return named


KIND_FIELDS = ("blocks", "ifs", "elseIfs", "elses", "switches", "arms", "wrappers", "stepParents", "scopeEnds")


def table(root):
    src = open(os.path.join(root, "src", "tanglelang.h"), encoding="utf-8").read()
    lists = {m.group(1): re.findall(r'"([^"]+)"', m.group(2))
             for m in re.finditer(r"inline constexpr std::string_view (k\w+)\[\]\s*=\s*\{([^}]*)\}", src)}
    rows_text = src[src.index("kTangleLangs = { {"):src.index("} };", src.index("kTangleLangs = { {"))]
    rows_text = re.sub(r"#ifdef RIPWIRE_HAVE_SYSTEMVERILOG.*?#endif\n", "", rows_text, flags=re.S)   # the default build's rows
    fails, rows, checked = [], 0, 0
    for row in re.finditer(r"\{ \.lang = Lang::(\w+)(.*?)\}(?=,\s*(?:\{ \.lang|$))", rows_text, re.S):
        lang, body = row.group(1), row.group(2)
        rows += 1
        if lang not in GRAMMARS:
            fails.append(f"{lang}: no grammar directory named in GRAMMARS (test/lib/tanglelangmatrix.py)")
            continue
        grammars = [symbols_of(os.path.join(root, "third_party", "deps", g, "src", "parser.c")) for g in GRAMMARS[lang]]
        for field, value in re.findall(r"\.(\w+) = ([^,}]+)", body):
            if field in KIND_FIELDS and not re.fullmatch(r"tanglekinds::k\w+\s*", value):
                fails.append(f"{lang} .{field} = {value.strip()}: a kind list must be a tanglekinds:: array, so this arm can read it")
        for field, name in re.findall(r"\.(\w+) = tanglekinds::(k\w+)", body):
            for kind in lists.get(name, [None]):
                checked += 1
                if kind is None or not grammars or not all(kind in g for g in grammars):
                    fails.append(f"{lang} .{field}: `{kind}` ({name}) is not a named, visible node kind of every grammar in {GRAMMARS[lang]}")
    if rows != len(GRAMMARS):
        fails.append(f"read {rows} rows of kTangleLangs, want {len(GRAMMARS)} (one per Lang)")
    if checked == 0:
        fails.append("no kind was checked")
    for f in fails:
        print("  FAIL  (t) " + f)
    if not fails:
        print(f"  PASS  (t) table: {checked} kinds in {rows} rows of src/tanglelang.h, each a named, visible node kind of its language's vendored grammar")
    return 1 if fails else 0


def rows_of_table(root):
    """[(Lang, row text)] and {list name: kinds / text} of src/tanglelang.h."""
    src = open(os.path.join(root, "src", "tanglelang.h"), encoding="utf-8").read()
    start = src.index("kTangleLangs = { {")
    rows_text = src[start:src.index("} };", start)]
    rows_text = re.sub(r"#ifdef RIPWIRE_HAVE_SYSTEMVERILOG.*?#endif\n", "", rows_text, flags=re.S)   # the default build's rows
    reasons = dict(re.findall(r'inline constexpr std::string_view (k\w+)\s*=\s*"([^"]*)";', src))
    return re.findall(r"\{ \.lang = Lang::(\w+)(.*?)\}(?=,\s*(?:\{ \.lang|$))", rows_text, re.S), reasons


def minor_of(root):
    rows, reasons = rows_of_table(root)
    out = []
    for lang, body in rows:
        if ".gate = TangleGate::Minor" in body:
            why = re.search(r"\.minorWhy = (k\w+)", body)
            out.append((lang, reasons.get(why.group(1), "") if why else ""))
    return out


# the name each language goes by in prose
PROSE = {"Cpp": "C++", "C": "C", "ObjC": "ObjC", "Python": "Python", "TypeScript": "TS", "JavaScript": "JS", "CSharp": "C#", "Php": "PHP"}
# A language the table reads steering locals in that the steer= legend row does not name yet: legend wording is approved text, so
# the row waits for its wording. A name here that the legend already has, or that the table dropped, fails the arm.
STEER_LEGEND_PENDING = {"Dart", "Kotlin", "Swift"}


def prose_list(text, pattern, where, fails):
    m = re.search(pattern, text, re.S)
    if not m:
        fails.append(f"{where}: the sentence that lists the languages was not found")
        return None
    return {n.strip() for n in re.split(r",\s*|\s+and\s+", " ".join(m.group(1).split())) if n.strip()}


def drift(root):
    rows, _ = rows_of_table(root)
    minor = {PROSE.get(lang, lang) for lang, _ in minor_of(root)}
    steer_all = {lang for lang, body in rows if ".steerDecl = SteerDecl::" in body}
    steer = {PROSE.get(lang, lang) for lang in steer_all - STEER_LEGEND_PENDING}
    fails, compared = [], 0

    def same(where, got, want):
        nonlocal compared
        if got is None:
            return
        compared += 1
        if got != want:
            fails.append(f"{where}: names {sorted(got - want)} the table does not, lacks {sorted(want - got)}")

    read = lambda *p: open(os.path.join(root, *p), encoding="utf-8").read()
    help_text = re.sub(r'"\s*\n\s*"', "", read("src", "qdkind_tangle.h"))   # tangle_kind::kLegend (QD-KINDS step 8; verbs_quality.h's kQdTangleLegend before)
    same("src/qdkind_tangle.h (the tangle legend)", prose_list(help_text, r"In ([A-Z][^.]*?) a tangle row that would gate", "src/qdkind_tangle.h", fails), minor)
    same("src/compactlegend.h (steer= legend row)", prose_list(read("src", "compactlegend.h"), r"absent at 0; read in ([^;]*?); elsewhere steer= is not measured", "src/compactlegend.h", fails), steer)
    frag = os.path.join(root, "changelog.d", "tangle-minor-langs.md")
    if os.path.exists(frag):
        same("changelog.d/tangle-minor-langs.md", prose_list(read("changelog.d", "tangle-minor-langs.md"), r"(?m)^In ([A-Z][^.]*?), a flat switch", "changelog.d/tangle-minor-langs.md", fails), minor)
    stale = sorted(STEER_LEGEND_PENDING - steer_all)
    if stale:
        fails.append(f"STEER_LEGEND_PENDING names {stale}, which the table reads no steering locals in")
    if not minor or compared < 2:
        fails.append(f"compared {compared} prose lists against {len(minor)} Minor languages")
    for f in fails:
        print("  FAIL  (d) " + f)
    if not fails:
        print(f"  PASS  (d) drift: {compared} prose lists name the table's {len(minor)} Minor languages / {len(steer)} steered ones"
              f" (legend wording pending for: {', '.join(sorted(STEER_LEGEND_PENDING)) or 'none'})")
    return 1 if fails else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "minor":
        for lang, why in minor_of(sys.argv[2]):
            print(f"{lang}\t{why}")
        sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == "drift":
        sys.exit(drift(sys.argv[2]))
    if len(sys.argv) == 4 and sys.argv[1] == "matrix":
        sys.exit(matrix(sys.argv[2], sys.argv[3]))
    if len(sys.argv) == 4 and sys.argv[1] == "variants":
        sys.exit(variants(sys.argv[2], sys.argv[3]))
    if len(sys.argv) == 3 and sys.argv[1] == "scope":
        sys.exit(scope(sys.argv[2]))
    if len(sys.argv) == 3 and sys.argv[1] == "wide":
        sys.exit(wide(sys.argv[2]))
    if len(sys.argv) == 3 and sys.argv[1] == "table":
        sys.exit(table(sys.argv[2]))
    sys.exit(__doc__)
