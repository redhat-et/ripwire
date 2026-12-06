#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/cache"
export XDG_CACHE_HOME="$TMP/cache"
cp -R "$ROOT/test/clojurefix" "$TMP/fix"

"$BIN" "$TMP/fix" --no-cache >"$TMP/cold.xml"
xmllint --noout "$TMP/cold.xml"
python3 - "$TMP/cold.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
t = ET.parse(sys.argv[1])
files = {f.get('p') for f in t.iter('f')}
assert files == {'core.clj', 'browser.cljs', 'shared.cljc', 'tasks.bb'}, files
rows = list(t.iter('s'))
names = {s.get('n').split('/')[0] for s in rows}
expected = {'sample.core', 'sample.browser', 'sample.shared', 'sample.tasks', 'answer', 'cached',
            'square', 'cube', 'doto', 'secret', 'unless', 'area', 'Greeter', 'Person', 'Counter', 'quoted', 'interop',
            'run', 'render', 'shared', 'task', 'quoted-holder', 'route', 'spaced', 'commented',
            'gap-call', 'comment-call', 'comment-holder', 'join', 'qualified-join', 'documented',
            'nested-quote', 'nested-discard', 'nested-comment', 'comment-not-head', 'comment-x',
            'comment-x-holder', 'before-discard', 'after-discard', 'quoted-macro', 'a', 'b',
            'syntax-quote-hole', 'live-hole-control', 'plain-call', 'meta-call', 'tag-call', 'stacked-meta-call',
            'quoted-meta', 'special-form-metadata', 'metadata-not-call', 'fn-literal', 'fn-literal-two-arg',
            'meta-fn-literal', 'quoted-fn-literal', 'special-form-literal', 'param-head-literal'}
assert names == expected, (names, expected)
by = {s.get('n').split('/')[0]: s for s in rows}
for name, kind in {'answer':'var', 'cached':'var', 'square':'fn', 'unless':'macro',
                   'Greeter':'iface', 'Person':'cls', 'Counter':'cls'}.items():
    assert by[name].get('t') == kind, (name, by[name].attrib)
# Review N1: a defmacro's signature includes its name. The grammar names every list child `value:`, and the C
# `#define` fallback once read that field as the macro body, so the span ended before the name and every
# defmacro row carried extent_suspect="name". Near misses: a defn, and a macro with a docstring and attr-map.
for name in ('unless', 'documented', 'square', 'secret'):
    assert by[name].get('extent_suspect') is None, (name, by[name].attrib)
assert by['documented'].get('t') == 'macro', by['documented'].attrib
print('PASS defmacro and defn rows carry no extent_suspect (signature includes the name)')
def calls(name):
    return {c.get('n').split('/')[0] for c in by[name].iter('c')}
assert 'square' in calls('secret'), calls('secret')
assert 'secret' in calls('run'), calls('run')
assert 'square' in calls('render'), calls('render')
assert 'render' in calls('task'), calls('task')
for name in ('spaced', 'commented', 'gap-call', 'comment-call'):
    assert 'square' in calls(name), (name, calls(name))
assert 'square' not in calls('quoted-holder'), calls('quoted-holder')
assert 'square' not in calls('comment-holder'), calls('comment-holder')
# Arm 1 (#548): metadata before a list head does not hide the call; a quoted metadata call stays
# inert, metadata on a non-call records nothing, and a metadata-prefixed special form stays excluded.
# `doto` has an in-tree def (core.clj), so a special form leaking past the gate would resolve and fail here;
# mutant check 2026-11-21 (lane land-715): with the specialForms test removed this arm goes red on ('doto').
for name in ('plain-call', 'meta-call', 'tag-call', 'stacked-meta-call'):
    assert calls(name) == {'square'}, (name, calls(name))
assert calls('quoted-meta') == set(), calls('quoted-meta')
assert calls('special-form-metadata') == set(), calls('special-form-metadata')
assert calls('metadata-not-call') == set(), calls('metadata-not-call')
print('PASS metadata-prefixed calls extracted; quoted metadata and special forms stay inert')
# Arm 2 (#548): an anonymous function literal whose head is a symbol records that call (`#(cube %)` is
# `(fn* [x] (cube x))`), also under metadata. Near misses: a call nested in the literal already worked and
# stays as it was; a quoted literal stays inert; a special-form head (`if`, and `doto`, which has an in-tree
# def, so a leak past the special-form gate would resolve and fail here) records nothing; a parameter head
# (`#(%)`, `#(%1 %2)`) names no definition and is never guessed into one.
for name in ('fn-literal', 'meta-fn-literal'):
    assert calls(name) == {'cube'}, (name, calls(name))
assert calls('fn-literal-two-arg') == {'square'}, calls('fn-literal-two-arg')
assert calls('quoted-fn-literal') == set(), calls('quoted-fn-literal')
assert calls('special-form-literal') == set(), calls('special-form-literal')
assert calls('param-head-literal') == set(), calls('param-head-literal')
print('PASS fn-literal heads extracted; quoted literals, special forms and parameter heads stay out')
# Slice 8a: nested inert forms drop their calls; a live sibling proves the holder is still captured.
for name in ('nested-quote', 'nested-discard', 'nested-comment', 'quoted-macro'):
    assert calls(name) == {'secret'}, (name, calls(name))
assert by['quoted-macro'].get('t') == 'macro', by['quoted-macro'].attrib
print('PASS nested quote/discard/comment and quote inside defmacro keep only the live sibling')
# Only the exact list head comment is inert: a later symbol and comment-x leave square live.
assert calls('comment-not-head') == {'square'}, calls('comment-not-head')
assert calls('comment-x-holder') == {'comment-x', 'square'}, calls('comment-x-holder')
for name in ('before-discard', 'after-discard'):
    assert calls(name) == {'square'}, (name, calls(name))
assert 'discarded-value' not in names, names
print('PASS comment head near misses and discard of one def preserve neighbouring captures')
# KNOWN GAP (#449 follow-up: Clojure syntax-quote live holes, separate from slice 8a).
# In `(a ~(b)), b should be a call, but today's filter makes the whole syntax-quote inert.
# A future unquoting_lit / unquote_splicing_lit Live arm flips this assertion to {'b'};
# retain a as inert, and retain this fixture and arm when the gap moves. This migration does not fix it.
assert calls('live-hole-control') == {'b'}, calls('live-hole-control')
assert calls('syntax-quote-hole') == set(), ('known gap moved: flip this arm to {"b"}', calls('syntax-quote-hole'))
print('PASS known syntax-quote/unquote gap: b is currently inert; future live-hole follow-up flips this arm')
# KNOWN GAP (shared resolver, not Clojure): a qualifier that names no definition still reaches the
# bare-name ladder, so str/join binds the in-tree join. The maintainers' shared refusal flips this arm.
# When it goes red, assert 'join' not in these calls; retain the fixture and the arm.
assert 'join' in calls('qualified-join'), ('known gap moved: flip this arm to "not in"', calls('qualified-join'))
print('PASS known shared resolver gap: str/join currently binds the in-tree join')
print('PASS Clojure definitions, kinds, calls, quote/discard negatives, and four extensions')
PY

"$BIN" "$TMP/fix" --callers=square --no-cache >"$TMP/callers-square.xml"
python3 - "$TMP/callers-square.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
names = {s.get('n').split('/')[0] for s in ET.parse(sys.argv[1]).iter('s')}
for name in ('plain-call', 'meta-call', 'tag-call', 'stacked-meta-call'):
    assert name in names, (name, names)
for name in ('quoted-meta', 'special-form-metadata'):
    assert name not in names, (name, names)
print('PASS --callers=square names the metadata-prefixed callers and not the inert forms')
PY

"$BIN" "$TMP/fix" --callers=cube --no-cache >"$TMP/callers-cube.xml"
python3 - "$TMP/callers-cube.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
names = {s.get('n').split('/')[0] for s in ET.parse(sys.argv[1]).iter('s')}
for name in ('fn-literal', 'meta-fn-literal'):
    assert name in names, (name, names)
for name in ('quoted-meta', 'quoted-fn-literal', 'param-head-literal'):
    assert name not in names, (name, names)
print('PASS --callers=cube names the fn-literal callers and not the quoted or parameter-head forms')
PY

"$BIN" "$TMP/fix" --metrics --no-cache >"$TMP/metrics.xml"
python3 - "$TMP/metrics.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
rows = [s for s in ET.parse(sys.argv[1]).iter('s') if s.get('n') == 'route']
assert len(rows) == 1, rows
assert rows[0].get('params') == '1', rows[0].attrib
PY

# #874: controls are list heads, not grammar control nodes. Keep this corpus separate from the extraction fixture.
mkdir "$TMP/metrics"
cat >"$TMP/metrics/probe.clj" <<'CLJ'
(ns probe.core)
(defn nested-doseq [xs ys]
  (doseq [x xs]
    (doseq [y ys]
      (when (= x y)
        (println x)))))
(defn plain [x] (inc x))
(defn call-around-if [x] (println (if x 1 0)))
(defn when-ready [x] x)
(defn prefix-miss [x] (when-ready x))
(defn inert [x]
  '(when x x)
  `(if x x x)
  #_(while x x)
  (quote (for [n x] n))
  (comment (if x x x)))
(defn metadata-head [x] ^:tag (#_(ignored) when x x))
(defn literal-control [] #(if % 1 0))
(defn shadow-param [when x] (when x))
(defn shadow-local [x] (let [when identity] (when x)))
(defn shadow-scope [x] (let [when identity] (when x)) (when x x))
(defn shadow-init [x] (let [when (when x identity)] (when x)))
(defn shadow-fn [x] ((fn [when] (when x)) identity))
(defn shadow-destructure [{:keys [when]} x] (when x))
(defn shadow-letfn [x] (letfn [(when [y] y)] (when x)))
(defn shadow-for [xs] (for [x xs :let [when identity]] (when x)))
(defn shadow-if-let [x] (if-let [when identity] (when x) (when x x)))
(defn shadow-argument [when x] (when (if x 1 0)))
(defn shadow-named-fn [] (fn when [x] (when x)))
(defn shadow-multi ([when x] (when x)) ([x] (when x x)))
(defn shadow-catch [x] (try x (catch Exception when (when x))))
(defn recur-only [x] (recur x))
(defn decisions [x xs]
  (if x 1 0)
  (if-not x 1 0)
  (when x x)
  (when-not x x)
  (if-let [n x] n 0)
  (when-let [n x] n)
  (if-some [n x] n 0)
  (when-some [n x] n)
  (doseq [n xs] (println n))
  (for [n xs] n)
  (dotimes [n 1] n)
  (while x nil)
  (loop [n x] (recur n)))
(defn cond-arms [x] (cond (= x 1) 10 (= x 2) 20))
(defn condp-arms [x] (condp = x 1 10 2 20))
(defn case-arms [x] (case x 1 10 2 20))
(defn deep [x]
  (when x
    (when x
      (when x
        (when x
          x)))))
; Former KNOWN GAPs of #874 (names kept): a trailing default and a cond keyword test are the fall-through arm (no
; decision, as a C-family default:), condp's `:>>` clause is three forms, and a case label list is one arm.
(defn gap-cond-default [x] (cond x 1 :else 0))
(defn gap-condp-arrow [x] (condp some x [1] :>> first))
(defn gap-condp-default [x] (condp = x 1 10 0))
(defn gap-case-default [x] (case x 1 10 0))
(defn gap-case-group [x] (case x (when if) 10))
(defn cond-else [x y] (cond x 1 y 2 :else 0))
(defn condp-mixed [x] (condp some x [1] :>> first [2] :>> second 0))
(defn case-mixed [x] (case x 1 10 (2 3) 20 0))
; #997 review (case test spans recorded once per case list): a case nested in an outer case's result keeps both label
; sets inert, including the outer label that follows the inner case in the file.
(defn case-nested [x y] (case x 1 (case y (when if) 2 3) (when 3) 4 0))
; #997 review: namespaced :keys directives and qualified entries bind the local name; a :keys local of another name
; and an :or default do not.
(defn shadow-ns-keys [{:app/keys [when]} x] (when x))
(defn shadow-ns-entry [{:keys [app/when]} x] (when x))
(defn shadow-kwd-entry [{:keys [:app/when]} x] (when x))
(defn keys-near-miss [{:app/keys [whenever] :or {whenever when}} x] (when x))
; #997 review: each arity clause of a multi-arity letfn spec is its own parameter scope.
(defn shadow-letfn-multi [x] (letfn [(g ([when] (when x)) ([a b] a))] (g identity)))
(defn letfn-multi-other [x] (letfn [(g ([when] when) ([a b] (when a b)))] (g identity)))
; #997 review: a local named comment is an ordinary call whose arguments run; quote is a special form, never shadowed.
(defn shadow-comment [comment x] (comment (if x 1 0)))
(defn shadow-quote [quote x] (quote (if x 1 0)))
; CodeRabbit #1009 #27/#28: a clojure.core/-qualified binding head binds as the bare one does; when-first binds as when-let does.
(defn shadow-core-let [x] (clojure.core/let [when identity] (when x)))
(defn shadow-when-first [xs] (when-first [when xs] (when xs)))
CLJ
"$BIN" "$TMP/metrics" --metrics --no-cache >"$TMP/control-metrics.xml"
python3 - "$TMP/control-metrics.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
rows = {s.get('n'): s for s in ET.parse(sys.argv[1]).iter('s')}
expected = {
    'nested-doseq': (4, 3, 6), 'plain': (1, 0, 0), 'call-around-if': (2, 1, 1),
    'prefix-miss': (1, 0, 0), 'inert': (1, 0, 0), 'metadata-head': (2, 1, 1),
    'literal-control': (2, 1, 1), 'shadow-param': (1, 0, 0), 'shadow-local': (1, 0, 0),
    'shadow-scope': (2, 1, 1), 'shadow-init': (2, 1, 1), 'shadow-fn': (1, 0, 0),
    'shadow-destructure': (1, 0, 0), 'shadow-letfn': (1, 0, 0), 'shadow-for': (2, 0, 0),
    'shadow-if-let': (3, 2, 3), 'shadow-argument': (2, 1, 1), 'shadow-named-fn': (1, 0, 0),
    'shadow-multi': (2, 1, 1), 'shadow-catch': (2, 1, 1), 'recur-only': (1, 0, 0), 'decisions': (14, 1, 12),
    'cond-arms': (3, 1, 1), 'condp-arms': (3, 1, 1), 'case-arms': (3, 1, 1), 'deep': (5, 4, 10),
    # The five former known gaps, flipped by the #997 review fix (each was (1, 1, 1)); keep the fixtures.
    'gap-cond-default': (2, 1, 1), 'gap-condp-arrow': (2, 1, 1), 'gap-condp-default': (2, 1, 1),
    'gap-case-default': (2, 1, 1), 'gap-case-group': (2, 1, 1),
    'cond-else': (3, 1, 1), 'condp-mixed': (3, 1, 1), 'case-mixed': (3, 1, 1), 'case-nested': (4, 2, 3),
    'shadow-ns-keys': (1, 0, 0), 'shadow-ns-entry': (1, 0, 0), 'shadow-kwd-entry': (1, 0, 0), 'keys-near-miss': (2, 1, 1),
    'shadow-letfn-multi': (1, 0, 0), 'letfn-multi-other': (2, 1, 1),
    'shadow-comment': (2, 1, 1), 'shadow-quote': (1, 0, 0),
    'shadow-core-let': (1, 0, 0), 'shadow-when-first': (2, 1, 1),
}
failures = []
for name, want in expected.items():
    row = rows.get(name)
    got = tuple(int(row.get(k, '-1')) for k in ('cx', 'nest', 'ccx')) if row is not None else None
    if got != want:
        failures.append(f'{name}: expected cx/nest/ccx={want}, got {got}')
if failures:
    for failure in failures:
        print('FAIL Clojure control metrics:', failure)
    sys.exit(1)
assert rows['deep'].get('humps') == '1', rows['deep'].attrib
assert 0 < int(rows['deep'].get('deep', '0')) <= int(rows['deep'].get('loc', '0')), rows['deep'].attrib
print(f'PASS Clojure control metrics: {len(expected)} exact cases, including the 5 former known-gap layouts; deep/humps present')
PY
"$BIN" "$TMP/metrics" --metrics >"$TMP/control-warm-a.xml"
"$BIN" "$TMP/metrics" --metrics >"$TMP/control-warm-b.xml"
cmp "$TMP/control-metrics.xml" "$TMP/control-warm-a.xml"
cmp "$TMP/control-warm-a.xml" "$TMP/control-warm-b.xml"
echo 'PASS Clojure control metrics: cold/warm output is byte-identical'

mkdir "$TMP/rules"
printf '%s\n' '- id: clojure-symbol' '  language: clj' '  severity: warn' \
    '  message: symbol found' '  query: |' '    (sym_lit name: (sym_name) @hit)' >"$TMP/rules/clj.yml"
"$BIN" "$TMP/fix" --lint-rules="$TMP/rules" --no-cache >"$TMP/lint.xml"
rg -q 'rule="clojure-symbol"' "$TMP/lint.xml"

"$BIN" "$TMP/fix" >"$TMP/warm-a.xml"
"$BIN" "$TMP/fix" >"$TMP/warm-b.xml"
cmp "$TMP/cold.xml" "$TMP/warm-a.xml"
cmp "$TMP/warm-a.xml" "$TMP/warm-b.xml"
( cd "$TMP" && "$BIN" fix --no-cache >"$TMP/relative.xml" )
python3 - "$TMP/cold.xml" "$TMP/relative.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
def facts(p):
    root = ET.parse(p).getroot()
    root.attrib.pop('root', None)
    root.attrib.pop('est_tokens', None)
    return ET.tostring(root)
assert facts(sys.argv[1]) == facts(sys.argv[2])
PY
"$BIN" "$TMP/fix" --skipped --no-cache >"$TMP/skipped.xml"
rg -q '<lang n="clj" files="4"' "$TMP/skipped.xml"
if rg -q 'degraded-parse' "$TMP/skipped.xml"; then
    echo 'Unexpected degraded Clojure parse' >&2
    exit 1
fi
"$BIN" "$TMP/fix" --deps --no-cache >"$TMP/deps.xml"
if rg -q 'dep_langs="[^"]*clj' "$TMP/deps.xml"; then
    echo 'Unexpected Clojure dependency capability' >&2
    exit 1
fi
"$BIN" "$TMP/fix" --nonlocal-state --no-cache >"$TMP/nonlocal.xml"
rg -q 'unanalyzed_langs="clojure"' "$TMP/nonlocal.xml"
rg -q 'unanalyzed_files="4"' "$TMP/nonlocal.xml"
python3 - "$TMP/fix/core.clj" <<'PY'
import pathlib, sys
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = '(defn run [x] (secret x))'
assert old in s
p.write_text(s.replace(old, '(defn run [x] (square x))'))
PY
"$BIN" "$TMP/fix" --no-cache >"$TMP/mutated.xml"
python3 - "$TMP/mutated.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
rows = [s for s in ET.parse(sys.argv[1]).iter('s') if s.get('n').split('/')[0] == 'run']
assert len(rows) == 1
calls = {c.get('n').split('/')[0] for c in rows[0].iter('c')}
assert 'square' in calls and 'secret' not in calls, calls
PY
PATH="$(cd "$(dirname "$BIN")" && pwd):$PATH" "$BIN" "$TMP/fix" --doctor >"$TMP/doctor.xml"
rg -q '<c n="grammars" ok="1" loaded="27" expected="27"' "$TMP/doctor.xml"
echo 'clojurecheck: ALL PASS'
