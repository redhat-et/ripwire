#!/usr/bin/env bash
# pyreturnrecvcheck.sh — PY-RETURN-RECEIVERS: a Python method call on a call's result binds through the callee's return annotation.
#
#   `make().step()` (src/receiverevidence.h narrowPythonCallReceiver, LocalBindKind::RecvCall) and `eng = make(); eng.step()`
#   (LocalBindKind::CallResult / ReturnType, the call-result path resolveworker.h typeCallResults) bind Engine.step when make's ONE
#   resolved definition is annotated `-> Engine` and Engine's MRO defines step — and never Other.step, whose class merely shares the name.
#   The class name resolves like any Python name (src/graph.h buildPythonReturnClasses): same module, or the def's own imports.
#
# Fixture test/pyreturnrecvfix/m/: eng.py (classes + annotated factories), other.py (Other.step / Other.run), use.py (the callers).
#   POSITIVE (the caller must be a proven caller of the target: a row with no via="name" / split / ~ hedge)
#     drive2    make().step()                                  Engine.step   PY3a (the brief's gate)
#     drive3    eng = make(); eng.step()                       Engine.step
#     fwd       -> "Engine" (a string forward reference)       Engine.step
#     opt       -> Optional[Engine]                            Engine.step
#     mro       -> Sub, Sub(Engine) inherits step              Engine.step
#     awaited   eng = await amake()   (async def amake)        Engine.step
#     selfsolo  Solo.create().step(), create -> Self, Solo has no subclass      Solo.step
#     localimp  def-scoped `from m.eng import make_local`; make_local().step()   Engine.step   (other.py defines a make_local too)
#     localimp  ... and its INNER call keeps the def-scoped import pin            m/eng.py:make_local
#               (a RecvCall record must bind no name: ingest keeps the inner callee's name out of Binding::var, which the def-scoped
#               import poison and the LEGB tables read as a local of that name)
#   NEGATIVE / GUARD (the caller must NOT be proven; its call site must still be seen: a hedged row or a declined count)
#     drive3 / drive2 on Other.step                            PY3b: the name never wins over the annotation
#     union     -> Union[Engine, Solo]                         Engine.step
#     tvar      -> T (a TypeVar)                               Engine.step
#     proto     -> Proto (a typing.Protocol)                   Engine.step
#     reassigned  eng = make(); if flag: eng = make_other()    Engine.step
#     notawaited  eng = amake()  (the coroutine, never awaited) Engine.step
#     selfbase  Base.create().step(), Derived(Base) exists: Self may be Derived   Base.step
#     nomethod  make().run(): Engine has no run, Other does    Other.run
#
# Usage: bash test/pyreturnrecvcheck.sh [BIN]     (default build/ripwire; exits non-zero on any failure)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/pyreturnrecvfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home" RIPWIRE_HOME="$TMP/home"; mkdir -p "$HOME"
fail=0; judged=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

if [ ! -x "$BIN" ]; then echo "FAIL: no binary at $BIN"; exit 1; fi
echo "pyreturnrecvcheck: $( "$BIN" --version 2>/dev/null )"

# callers TAG SYM: the --callers answer for SYM into $TMP/TAG; a failed query fails every arm that reads it
callers(){ ( cd "$FIX" || exit 1; "$BIN" . --no-cache --callers="$2" --legend=compact ) >"$TMP/$1" 2>/dev/null; local rc=$?
           if [ "$rc" -ne 0 ] || [ ! -s "$TMP/$1" ]; then no "$1: --callers=$2 failed (rc=$rc), so its arms prove nothing"; : >"$TMP/$1"; fi; }
row(){ perl -pe 's/<!--.*?-->//g' "$TMP/$1" | grep -o "<s [^>]*n=\"$2\"[^>]*>" | head -1; }
# declined TAG: declined_calls= read off the answer's ripwire.callers/v1 root, and ONLY off a root that is there: an answer with
# no such root (a failed or empty run, a changed root) prints NOTHING, which every arm below fails as a premise. On a root that
# is there, an absent declined_calls= is 0 by the attribute's own present-only contract (compactlegend.h: absent at 0).
declined(){ local root; root=$( perl -pe 's/<!--.*?-->//g' "$TMP/$1" | grep -o '<callers schema="ripwire.callers/v1"[^>]*defs="[0-9][0-9]*"[^>]*>' | head -1 )
            if [ -z "$root" ]; then return 0; fi
            if printf '%s' "$root" | grep -q ' declined_calls="'; then printf '%s' "$root" | grep -o ' declined_calls="[0-9]*"' | tr -dc 0-9; else printf '0'; fi; }
seen(){ head -c 200 "$TMP/$1" | tr '\n' ' '; }
proven(){ [ -n "$1" ] && ! printf '%s' "$1" | grep -q 'via="name"\|prov="split"\|~s\|~n'; }

callers eng   m/eng.py:Engine.step
callers other m/other.py:Other.step
callers solo  m/eng.py:Solo.step
callers base  m/eng.py:Base.step
callers run   m/other.py:Other.run
callers ml    m/eng.py:make_local

for a in "eng drive2" "eng drive3" "eng fwd" "eng opt" "eng mro" "eng awaited" "solo selfsolo" "eng localimp" "ml localimp"; do
    set -- $a; r=$( row "$1" "$2" ); judged=$(( judged + 1 ))
    if proven "$r"; then ok "$2: a proven caller of $1 (row: $r)"
    else no "$2: expected a proven caller of $1 (row: ${r:-none})"; sed 's/^/        | /' "$TMP/$1"; echo; fi
done
for a in "other drive2" "other drive3" "eng union" "eng tvar" "eng proto" "eng reassigned" "eng notawaited" "base selfbase" "run nomethod"; do
    set -- $a; r=$( row "$1" "$2" ); d=$( declined "$1" ); e=$( row eng "$2" ); judged=$(( judged + 1 ))
    # seen: a row in this answer, a declined call in it, or the call bound elsewhere (PY3b: drive2/drive3 now land on Engine.step)
    if [ -z "$d" ]; then no "$2: premise: the $1 answer has no ripwire.callers/v1 root with defs= (saw: '$( seen "$1" )')"
    elif [ -z "$r" ] && [ "$d" -eq 0 ] && [ -z "$e" ]; then no "$2: the $1 answer neither lists nor declined the call (seen=0): the arm proves nothing"
    elif proven "$r"; then no "$2: bound as a proven caller of $1 (must stay hedged or declined; row: $r)"
    else ok "$2: not a proven caller of $1 (row: ${r:-none}; declined_calls=$d; Engine.step row: ${e:-none})"; fi
done

# determinism and warm == cold on the PY3a answer
rc=0
( cd "$FIX" && "$BIN" . --cache="$TMP/c.bin" --callers=m/eng.py:Engine.step --legend=compact ) >"$TMP/cold" 2>/dev/null || rc=1
( cd "$FIX" && "$BIN" . --cache="$TMP/c.bin" --callers=m/eng.py:Engine.step --legend=compact ) >"$TMP/warm" 2>/dev/null || rc=1
judged=$(( judged + 1 ))
if [ "$rc" -eq 0 ] && [ -s "$TMP/eng" ] && cmp -s "$TMP/eng" "$TMP/cold" && cmp -s "$TMP/cold" "$TMP/warm"; then ok "warm == cold == --no-cache"
else no "cache changes the answer (or a run failed / answered nothing)"; fi

if [ "$judged" -ne 19 ]; then no "judged $judged arms, expected 19"; fi
if [ "$fail" -eq 0 ]; then echo "ALL PASS (judged=$judged)"; else echo "SOME CHECKS FAILED"; exit 1; fi
