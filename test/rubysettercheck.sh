#!/usr/bin/env bash
# rubysettercheck.sh — gate for Ruby SETTER methods: `def name=(v)` definitions and `obj.name = v` call sites.
#
# Before the fix, two things were wrong at once, and they compounded:
#   1. `def name=(v)` was never indexed. tree-sitter-ruby names such a method with a (setter) node, and
#      queries/ruby/tags.scm's method pattern accepted only (identifier) and (operator). Ruby 2.6's own
#      stdlib (833 .rb files) carries 250 such rows, all invisible before this — 0 -> 250 measured with the
#      pre- and post-fix binaries on the same tree.
#   2. `w.name = 3` parses as (assignment left: (call method: (identifier))) — the SAME (call) shape as a read —
#      so the call rule captured a reference to `name`, and the resolver handed it to the GETTER `def name`. A
#      write was recorded as a read of a different method: a false edge, not a floor.
# The fix names the setter `name=` on both sides — the definition from the (setter) node's own text, the call
# site by reading the (assignment left:) parent in ingest — so the two meet by name like every other edge.
#
# Stated floor, pinned below so it stays a decision: a COMPOUND assignment `w.count += 1` reads AND writes
# (`count` then `count=`); one capture carries one name, so it keeps the getter edge only.
#
# Usage:  test/rubysettercheck.sh   |   RIPWIRE_BIN=asan/ripwire test/rubysettercheck.sh
# Exits non-zero on any failure. Does NOT edit test/regression.sh. Self-contained via mktemp.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" rubysettercheck   # a binary that cannot run fails every arm: stop before them

DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
FIX="$DIR/fix"; mkdir -p "$FIX"   # the corpus — outputs live in $DIR, never here (the crawl census would count them)

cat > "$FIX/s.rb" <<'RUBY'
class W
  def name
    @name
  end

  def name=(v)
    @name = v
  end

  def count
    @count
  end

  def count=(v)
    @count = v
  end

  def self.limit=(v)
    @limit = v
  end

  def rename(v)
    self.name = v
  end
end

class Other
  def name=(v)
    @n = v
  end
end

def writer(w)
  w.name = 3
end

def reader(w)
  w.name
end

def bumper(w)
  w.count += 1
end

def orwriter(w)
  w.count ||= 1
end

def pairwriter(a, b)
  a.count, b.count = 1, 2
end

def explicit(w)
  w.name=(4)
end

class Generated
  attr_accessor :gsize
  attr_writer   :gcolor
  attr_reader   :glabel
end

def attruser(g)
  g.gsize = 1
  g.gcolor = 2
  g.glabel
end

def chained(w)
  w.inner.name = 5
end
RUBY

MAP="$DIR/map.xml"
"$BIN" "$FIX" --no-cache >"$MAP" 2>"$DIR/map.err"
if [ $? -eq 0 ]; then ok "default map exits 0"; else no "default map exited non-zero: $( cat "$DIR/map.err" )"; fi
[ -s "$DIR/map.err" ] && no "unexpected stderr: $( head -3 "$DIR/map.err" )" || ok "clean stderr"
command -v xmllint >/dev/null 2>&1 && { if xmllint --noout "$MAP"; then ok "xmllint --noout"; else no "xmllint failed"; fi; }

SPLIT="$DIR/split"; sed 's/></>\n</g' "$MAP" >"$SPLIT"
rowOf(){ awk -v pat="$1" '$0 ~ pat{f=1;print;next} /^<s /{f=0} f' "$SPLIT"; }   # the <s> row matching an attribute + its <c> children (top-level defs carry no sc=, so pass n="…")

echo "=== setter definitions are indexed, scoped, and distinct from their getters ==="
if grep -q '<s t="method" n="name=" sc="W"' "$SPLIT"; then ok "def name=(v) → t=\"method\" n=\"name=\" sc=\"W\" (id s.rb::W::name=)"; else no "def name=(v) not indexed as W::name=: $( grep -o 'n="name[^"]*"[^>]*' "$SPLIT" | head -3 | tr '\n' ' ' )"; fi
if grep -q 'n="count=" sc="W"' "$SPLIT"; then ok "def count=(v) → W::count="; else no "def count=(v) not indexed"; fi
if grep -q 'n="limit=" sc="W"' "$SPLIT"; then ok "def self.limit=(v) → W::limit= (singleton setter)"; else no "def self.limit=(v) not indexed"; fi
if grep -q 'n="name=" sc="Other"' "$SPLIT"; then ok "Other#name= indexed separately"; else no "Other#name= not indexed"; fi
if grep -q '<s t="method" n="name" sc="W"' "$SPLIT"; then ok "getter def name still indexed as W::name"; else no "getter W::name missing"; fi
# SYMBOL rows only (`<s `): since FE-B a map <c n="name" via="name"/> callee row also has `n="name" ` followed by a space,
# and it is a call, not a definition — the count this arm makes is of definitions named `name`.
if [ "$( grep -c '^<s [^>]*n="name" ' "$SPLIT" )" -eq 1 ]; then ok "exactly one symbol named name (the getter)"; else no "expected one getter row, got $( grep -c '^<s [^>]*n="name" ' "$SPLIT" )"; fi

echo "=== a setter CALL edges to the setter, never to the getter ==="
WR="$( rowOf 'n="writer" ' )"
if echo "$WR" | grep -q '<c n="name="'; then ok "writer: w.name = 3 → edge to name="; else no "writer: no edge to name=: $WR"; fi
echo "$WR" | grep -q '<c n="name"/>\|<c n="name" ' && no "writer: w.name = 3 ALSO edges to the getter name (false edge)" || ok "writer: no edge to the getter name"
RD="$( rowOf 'n="reader" ' )"
if echo "$RD" | grep -q '<c n="name"'; then ok "reader: w.name → edge to the getter name (unchanged)"; else no "reader: lost the getter edge: $RD"; fi
echo "$RD" | grep -q '<c n="name="' && no "reader: a plain read edges to name=" || ok "reader: no edge to name="
RN="$( rowOf 'n="rename" sc="W"' )"
if echo "$RN" | grep -q '<c n="name="'; then ok "rename: self.name = v → edge to name="; else no "rename: no edge to name=: $RN"; fi
echo "$RN" | grep -q 'amb=' && no "rename: self.name = v stayed ambiguous between W::name= and Other::name= (Rule 1 should pin the self receiver)" || ok "rename: pinned to W::name= (self receiver, no amb=)"
echo "$RN" | grep -q '<c n="name"/>\|<c n="name" ' && no "rename: self.name = v also edges the getter" || ok "rename: no edge to the getter"

echo "=== stated floor: compound assignment keeps the getter edge only ==="
BP="$( rowOf 'n="bumper" ' )"
if echo "$BP" | grep -q '<c n="count"'; then ok "bumper: w.count += 1 → edge to count (the read half)"; else no "bumper: lost the getter edge: $BP"; fi
echo "$BP" | grep -q '<c n="count="' && no "bumper: w.count += 1 edges count= — the floor moved; update this gate AND the tags.scm header" || ok "bumper: no edge to count= (floor, stated)"

echo "=== the OTHER two stated floors, pinned so they stay decisions ==="
# rubyCallIsAssignmentTarget reads a plain (assignment) only. Two more Ruby write spellings are therefore
# floors, named in src/ingest_names.h and asserted here so a change to either has to come through this gate:
#   * (operator_assignment) `w.count ||= 1` — like `+=`, it reads AND writes; one capture carries one name.
#   * (left_assignment_list) `a.count, b.count = 1, 2` — the targets sit one level deeper than `left:`.
OW="$( rowOf 'n="orwriter" ' )"
if echo "$OW" | grep -q '<c n="count"'; then ok "orwriter: w.count ||= 1 → edge to the getter count (the read half)"; else no "orwriter: lost the getter edge: $OW"; fi
echo "$OW" | grep -q '<c n="count="' && no "orwriter: w.count ||= 1 edges count= — the floor moved; update this gate, src/ingest_names.h AND the tags.scm header" || ok "orwriter: no edge to count= (floor, stated)"
PW="$( rowOf 'n="pairwriter" ' )"
if echo "$PW" | grep -q '<c n="count"'; then ok "pairwriter: a.count, b.count = 1, 2 → getter edge only (the read half)"; else no "pairwriter: lost the getter edge: $PW"; fi
echo "$PW" | grep -q '<c n="count="' && no "pairwriter: a multiple assignment edges count= — the floor moved; update this gate AND src/ingest_names.h" || ok "pairwriter: no edge to count= (floor, stated)"

echo "=== REVERSED floor (parser version 121): the class-level attribute DSL DOES define symbols — as Vars ==="
# This gate used to pin the opposite: "attr_* generate no indexed methods; a write against one is an honest
# NOTHING". The DSL capture reversed it deliberately — a class-level `attr_*`/`attribute` call mints Var defs
# (one per simple_symbol argument, plus the `<x>=` setter for the writer-side macros) — so the generated names
# are now symbols, the writes BIND, and the edges below are the graph half of the reversal. See queries/ruby/
# tags.scm's header, CHANGELOG.md, and test/rubyattrscheck.sh; this gate keeps the per-verb spellings honest.
if grep -q '<s t="var" n="gsize" sc="Generated"' "$SPLIT" && grep -q '<s t="var" n="gsize=" sc="Generated"' "$SPLIT"; \
    then ok "attr_accessor :gsize → Var gsize + Var gsize="; else no "attr_accessor Var rows missing: $( grep -o 'n="gsize[^"]*"[^>]*' "$SPLIT" | head -3 | tr '\n' ' ' )"; fi
if grep -q '<s t="var" n="gcolor=" sc="Generated"' "$SPLIT" && ! grep -q '<s t="var" n="gcolor" sc="Generated"' "$SPLIT"; \
    then ok "attr_writer :gcolor → Var gcolor= ONLY (no bare-name def)"; else no "attr_writer Var rows wrong: $( grep -o 'n="gcolor[^"]*"[^>]*' "$SPLIT" | head -3 | tr '\n' ' ' )"; fi
if grep -q '<s t="var" n="glabel" sc="Generated"' "$SPLIT" && ! grep -q '<s t="var" n="glabel=" sc="Generated"' "$SPLIT"; \
    then ok "attr_reader :glabel → Var glabel ONLY (no setter def)"; else no "attr_reader Var rows wrong: $( grep -o 'n="glabel[^"]*"[^>]*' "$SPLIT" | head -3 | tr '\n' ' ' )"; fi
AU="$( rowOf 'n="attruser" ' )"
if echo "$AU" | grep -q '<c n="gsize="' && echo "$AU" | grep -q '<c n="gcolor="' && echo "$AU" | grep -q '<c n="glabel"'; \
    then ok "attruser: the writes bind to the Var setters and the read to the Var reader — reversal visible in the graph, not only the table"; else no "attruser edges wrong: $AU"; fi

echo "=== the two write spellings that DO reach the setter ==="
# `w.name=(4)` is the explicit call spelling and `w.inner.name = 5` a chained receiver: both are still an
# (assignment) whose `left:` is the (call), so both take the rename. Asserted because neither is obvious from
# the rule's wording, and a narrowing of it would silently lose them.
EX="$( rowOf 'n="explicit" ' )"
if echo "$EX" | grep -q '<c n="name="'; then ok "explicit: w.name=(4) → edge to name= (the explicit call spelling)"; else no "explicit: no edge to name=: $EX"; fi
echo "$EX" | grep -q '<c n="name"/>\|<c n="name" ' && no "explicit: w.name=(4) also edges the getter" || ok "explicit: no edge to the getter"
CH="$( rowOf 'n="chained" ' )"
if echo "$CH" | grep -q '<c n="name="'; then ok "chained: w.inner.name = 5 → edge to name= (the rename does not care how deep the receiver is)"; else no "chained: no edge to name=: $CH"; fi

echo "=== verbs address the setter by its own name ==="
CL="$( "$BIN" "$FIX" --no-cache --callers=name= 2>/dev/null )"
if echo "$CL" | grep -q 'count="4"'; then ok "--callers=name= reports count=4 (writer, rename, explicit, chained)"; else no "--callers=name= did not report count=4: $( echo "$CL" | grep -o '<callers[^>]*' )"; fi
if echo "$CL" | grep -q 'n="writer"' && echo "$CL" | grep -q 'n="W#rename"'; then ok "…listing writer and W#rename (Ruby member rows print Owner#name)"; else no "--callers=name= is missing writer or rename"; fi
CG="$( "$BIN" "$FIX" --no-cache --callers=W::name 2>/dev/null )"
echo "$CG" | grep -q 'n="writer"' && no "--callers=W::name lists writer — a setter call still reaches the getter" || ok "--callers=W::name does not list writer"
if echo "$CG" | grep -q 'n="reader"'; then ok "--callers=W::name lists reader"; else no "--callers=W::name is missing reader: $CG"; fi

echo "=== determinism ==="
"$BIN" "$FIX" --no-cache >"$DIR/b.xml" 2>/dev/null
if cmp -s "$MAP" "$DIR/b.xml"; then ok "byte-identical across two runs"; else no "output differs across runs"; fi

echo "=== mutation: turn the write into a read → the setter edge must vanish (non-tautological) ==="
MUT="$DIR/mut"; mkdir -p "$MUT"
sed 's/  w.name = 3/  w.name/' "$FIX/s.rb" >"$MUT/s.rb"
grep -q '^  w.name$' "$MUT/s.rb" || no "mutation did not apply"
MW="$( "$BIN" "$MUT" --no-cache 2>/dev/null | sed 's/></>\n</g' | awk '/n="writer" /{f=1;print;next} /^<s /{f=0} f' )"
echo "$MW" | grep -q '<c n="name="' && no "mutation: writer still edges name= after the write became a read" || ok "mutation: setter edge gone"
if echo "$MW" | grep -q '<c n="name"'; then ok "mutation: …and the read now edges the getter"; else no "mutation: the read did not edge the getter: $MW"; fi

echo
[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
