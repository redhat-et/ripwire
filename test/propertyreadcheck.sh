#!/usr/bin/env bash
# propertyreadcheck.sh — gate for PY-PROPERTY-READ: a Python attribute read `recv.p` RUNS the getter when recv's class
# defines `@property def p` (or `@cached_property`), so the read is a call of that getter.
#
# Before this rule a property read was no call at all: beets' `fix_art` reads `album.artpath` / `item.path` — getters that
# run code — and --callees / --callers / --impact never listed them (4 of the xf-wiring census items).
#
# THE RULE (queries/python/tags.scm @reference.property; ingest_binds.h propertyReadRef; ingest_binds.h dropReadsOfNoProperty;
# resolveworker.h pyPropertyGetterBits and the resolve loop's PY-PROPERTY-READ filter; parser version 374):
#   * the read is recorded as a RefRole::Subscript site named `p` (the same "implicit member call" role an element access
#     uses), so it is a call ONLY where a receiver rule PROVES the class: `self` in the class or a subclass, a typed
#     parameter, a constructed local, a field the class assigns;
#   * among that call's targets only a property GETTER survives: never the property's `@p.setter` def, never a plain
#     method of that name (`self.size` names a bound method; it runs nothing), never a by-name guess;
#   * a class-object read (`Cls.p`, `cls.p`) yields the property object and runs nothing;
#   * not a read: a method call's callee, an assignment's whole target (the setter runs), a `del` (the deleter), a
#     multiple-assignment target, a `with ... as o.p` target. A compound assignment `o.p += 1` runs the getter first and is kept;
#   * a read whose name no getter in the tree carries is erased at ingest (it can never bind), and --uses lists no
#     property-read row (the site is a use only as the call it is).
#
# Each negative arm first proves its decoy is live (the premise arm P0 binds the namesake `Other.port` through a real call),
# and the gate counts the rows it judged: zero judged rows is a FAIL, not a pass.
#
# Usage:  test/propertyreadcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire test/propertyreadcheck.sh
# Exits non-zero on any failure. Self-contained via mktemp.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "propertyreadcheck: BIN=$BIN"
fail=0
judged=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; judged=$(( judged + 1 )); return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }

DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
PY="$DIR/py"; mkdir -p "$PY"   # the corpus — outputs live in $DIR, never inside it

cat > "$PY/app.py" <<'PY'
from functools import cached_property


class Request:
    def __init__(self):
        self._port = 80

    @property
    def port(self):
        return self._port

    @port.setter
    def port(self, value):
        self._port = value

    @cached_property
    def total(self):
        return self._port * 2

    def size(self):
        return 1

    def read_self(self):
        return self.port

    def read_cached(self):
        return self.total

    def write_self(self):
        self.port = 3

    def drop_self(self):
        del self.port

    def bump(self):
        self.port += 1

    def method_ref(self):
        return self.size

    def with_store(self):
        with open("x") as self.port:
            pass


class Secure(Request):
    def read_inherited(self):
        return self.port


class Other:
    def port(self):
        return 0


class Holder:
    def __init__(self):
        self.req = Request()

    def via_field(self):
        return self.req.port


def read_typed(r: Request):
    return r.port


def read_built():
    r = Request()
    return r.port


def read_untyped(x):
    return x.port


def call_other():
    return Other().port()


def read_unknown(r: Request):
    return r.nothing_here


def class_read():
    return Request.port


class Factory(Request):
    @classmethod
    def by_cls(cls):
        return cls.port
PY

line_of(){ grep -n -- "$2" "$1" | head -1 | cut -d: -f1; }
GET=$(   line_of "$PY/app.py" 'def port(self):' )
SET=$(   line_of "$PY/app.py" 'def port(self, value):' )
TOT=$(   line_of "$PY/app.py" 'def total(self):' )
OTH=$(   grep -n 'def port(self):' "$PY/app.py" | sed -n 2p | cut -d: -f1 )
for v in GET SET TOT OTH; do
    case "${!v}" in ''|*[!0-9]*) echo "  FAIL  fixture line for $v is not numeric: '${!v}'"; exit 1 ;; esac
done

# one callees answer's <s> rows; the answer must have exited 0 and carried its <callees> root
callees(){ # name tag
    local out="$DIR/$2.xml"
    "$BIN" "$PY" --callees="$1" --no-cache > "$out" 2> "$DIR/$2.err"
    local rc=$?
    if [ $rc -ne 0 ] || ! grep -q '<callees ' "$out"; then
        no "$2: --callees=$1 did not answer (rc=$rc): $( head -c 300 "$DIR/$2.err" )"
        return 1
    fi
    grep -o '<s t="[^"]*" n="[^"]*" p="[^"]*"[^>]*>' "$out" > "$DIR/$2.rows"
    return 0
}
has_row(){ grep -qF -- "n=\"$2\" p=\"$3\"" "$DIR/$1.rows"; }
# any row naming a `port` / `total` / `size` def at all (bare or Owner-qualified)
no_prop_row(){ ! grep -qE -- 'n="([^"]*[.#:])?(port|total|size|nothing_here)"' "$DIR/$1.rows"; }

echo "== premise: the decoy namesake Other.port is indexed and binds through a real call"
if callees call_other p0; then
    if has_row p0 Other.port "app.py:$OTH"; then ok "P0 call_other -> Other.port app.py:$OTH (the by-name decoy is live)"
    else no "P0 call_other should call Other.port at app.py:$OTH: $( tr '\n' ' ' < "$DIR/p0.rows" )"; fi
fi

echo "== a read of a property on a proven receiver calls the GETTER (never the setter, never the namesake)"
pos(){ # name tag owner.def line what
    if callees "$1" "$2"; then
        if has_row "$2" "$3" "app.py:$4" && ! has_row "$2" Request.port "app.py:$SET" && ! has_row "$2" Other.port "app.py:$OTH" \
           && ! grep -q 'via=\|amb=' "$DIR/$2.rows"; then ok "R $5: $1 -> $3 app.py:$4 (getter only, proven)"
        else no "R $5: $1 should call $3 at app.py:$4 and nothing else of that name: $( tr '\n' ' ' < "$DIR/$2.rows" )"; fi
    fi
}
pos read_self      r1 Request.port  "$GET" "self.p in the class"
pos read_cached    r2 Request.total "$TOT" "@cached_property"
pos read_inherited r3 Request.port  "$GET" "self.p in a subclass reaches the base's getter"
pos read_typed     r4 Request.port  "$GET" "a typed parameter"
pos read_built     r5 Request.port  "$GET" "a constructed local"
pos via_field      r6 Request.port  "$GET" "a field the class assigns (self.req = Request())"
pos bump           r7 Request.port  "$GET" "o.p += 1 runs the getter first"

echo "== not a getter call: no edge, no hedge"
neg(){ # name tag what
    if callees "$1" "$2"; then
        if no_prop_row "$2"; then ok "N $3: $1 has no property row"
        else no "N $3: $1 must make no edge: $( tr '\n' ' ' < "$DIR/$2.rows" )"; fi
    fi
}
neg write_self   n1 "an assignment's whole target runs the setter, not the getter"
neg drop_self    n2 "del o.p runs the deleter"
neg with_store   n8 "with ... as self.p stores into p: the setter runs, not the getter"
neg method_ref   n3 "a plain method read as a value (self.size) runs nothing"
neg read_untyped n4 "an untyped receiver, with the Other.port namesake in the tree (no by-name guess)"
neg read_unknown n5 "a typed receiver whose class has no such attribute"
neg class_read   n6 "a class-object read (Request.port) yields the property object, runs no getter"
neg by_cls       n7 "cls.p in a classmethod is the class object too"

echo "== the site is a use only as the call it is (--uses lists no property-read row)"
"$BIN" "$PY" --uses=port --no-cache > "$DIR/u.xml" 2>/dev/null; urc=$?
if [ $urc -eq 0 ] && grep -q '<uses' "$DIR/u.xml" && ! grep -q 'role="subscript"' "$DIR/u.xml"; then ok "U --uses=port carries no role=\"subscript\" row"
else no "U --uses=port (rc=$urc) leaked a subscript row or did not answer"; fi

echo "judged $judged arms"
[ "$judged" -gt 0 ] || no "the gate judged zero arms"
[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
