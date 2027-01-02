#!/usr/bin/env bash
# forcallerhopcheck.sh — THE CALLER HOP of a name-exact --for answer about ONE function (lane mf1-nx; src/forcallerhop.h).
#
# THE CONTRACT THIS PINS (arms tagged [P] are RED on the pre-change binary 27eddee1; [G] arms are twins and near-miss negatives
# that hold on both binaries and must keep holding — PROCESS rule 4, no gate erosion):
#
#   TRIGGER  CLI --for (XML, compact and full legends) on the name-exact route whose body candidates are ONE function (every
#            candidate a function or method of the same name and scope), in the DEFAULT regime.
#   WHAT     <callers of= shown= total= capped= [d2= shown_d2= d2_capped=] next="--impact=OF"> after the tail, before <bodies>: the
#            callers verb's 1-hop rows <s t= n= [sc=] p=file:line [via="name"] [sites_at=]>, then d="2" rows (callers of the
#            shown callers, at most 4); 16 first-hop rows at most, the rest counted (total=, capped="1").
#   NOT      a struct, a variable, a conceptual question, --json, --signatures-only, --detail=1, --token-budget=N and
#            RIPWIRE_NO_CALLER_HOP=1 carry none (byte-identical to the hop-off answer).
#
# Arms:
#   P1 [P] --for=start_server: <callers> lists connect_client and run_client with sites_at=, main as d="2", next=--impact=start_server
#   P2 [P] the 20-caller fan: shown="16" total="20" capped="1"
#   P3 [P] a C++ method (Canvas::Repaint) carries its caller, of= qualified; [G] --for=Draw bodies two classes' Draw: no hop
#   P8 [P] a caller matched by name alone (Python pool.handle_job) carries via="name"
#   P4 [P] the clause rides in both legends when the hop does (compact and full), and defines every attribute the element carries
#   P5 [G] prefix identity: the answer minus <callers> and its clause, est_tokens masked, equals RIPWIRE_NO_CALLER_HOP=1 (both legends)
#   P6 [P] est_tokens(hop) > est_tokens(off)
#   P7 [G] next= pasted lists every caller (the --impact answer names connect_client, run_client and main)
#   N1 [G] no hop on a struct (ServerConfig), a variable (g_backlog_limit), a conceptual question
#   N2 [G] no hop, byte-identical to RIPWIRE_NO_CALLER_HOP=1: --json, --signatures-only, --detail=1, --token-budget=3000
#   F1 [P] fix round 1 (rv-mf1-nx B1/B2): no block on a C++ overload set, a method overload set, two same-named statics, a function
#          beside a same-named struct; [G] a declared-and-defined function (recall control) keeps its block, total= = --callers
#   B3 [P] a d="2" row carries via="name" when its own callers row does (Python driver(c): c.submit(None))
#   V1 [P] D2-VIA-INHERIT (rv-rra-delta (3)), Rust, Python, TS and C++: (a) a d=2 row reached only through a via="name" first-hop
#          row carries via="name" though its own edge is proven; (b) a d=2 row with one proven path (and one by-name) stays unhedged;
#          (c) [G] a d=2 row whose own edge into a proven first-hop row is by name keeps via="name"; (d) Python: a row with a proven edge
#          into the by-name hop and a by-name edge into the proven hop (no all-proven path) carries via="name"; (e) Python, fix round 1
#          (rv-d2-via S1): the only proven path runs through a first-hop row the 16-row cap hides (shown=16 total=17) — stays unhedged
#   Q1 [P] train 33 (MF1-NX x QUALNAME-1): every first-hop row's n= and p= equal the callers verb's own row; a member caller
#          folds its owner into n= (n="Client.submit", no sc=)
#   R1 [P] UPWARD-2HOP: an error-shaped task ("dependency cycle error") on the ranked route whose r=1 row is a narrow-funnel function
#          (verify_dag, 1 caller) carries <callers by="rank" of="verify_dag">: recompute_node, then recompute_dirty / recompute_edges d="2"
#   R2 [P] the ranked clause rides in both legends (the named-route clause does not) and defines every attribute the element carries
#   R3 [P] a 4-caller r=1 function is skipped and the next r=1..3 narrow funnel is the seed (the cockroach-01 shape: r=3)
#   R4 [G] every first-hop caller a test path: none   R5 [G] the same head, no error word: none   R6 [G] the narrow funnel at r>3: none
#   R7 [G] prefix identity vs RIPWIRE_NO_CALLER_HOP=1 (both legends)   R8 [P] est_tokens prices it
#   R9 [G] --json / --signatures-only / --token-budget=3000: byte-identical to the hop-off answer   R10 [P] first-hop rows = --callers rows
#   R11 [P] fix round 1 (F4): each error word of the language-neutral vocabulary (panicked, Traceback, raises, throws, segfault, crashed,
#       failing, ... and an error TYPE as one identifier: DependencyCycleError, dependency_cycle_error, ValueError) fires the hop
#   R12 [G] WHOLE WORD: failover, throwaway, terror, ErrorKind, raiser, crashpad, failsafe, errorless carry none (kills a substring match)
#   R13 [P] an explanation question (How does ... / Explain ... / Describe ...) carries none; [G] a where-question with a message-bearing row does
#   R14 [P] F5: the seed is the narrow funnel whose own body holds a string literal with >= 2 task words (rankword: lookup_word r=3, not
#       command_not_found_hook r=1; hook_user r=2 holds a ONE-word literal, below the bar); R15 [P] a question with no message-bearing narrow funnel carries none (a statement keeps R3's fallback)
#   R16 [P] F2: a seed whose only first-hop caller is a by-name match (Go interface, Python duck typing) carries none (rankgo, rankpy)
#   R16c [P] rankgo's closed twin (Store without its fmt.Stringer embed): the caller is a proven dispatch edge and the hop rides
#   X1 [G] determinism  X2 [G] xmllint well-formed  X3 [G] no "--" inside a legend comment
#
# Usage:  bash test/forcallerhopcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/forcallerhopcheck.sh
# BIN is $1, else RIPWIRE_BIN, else build/ripwire; the first output line names the binary used. Exits non-zero on any failure.

set -u
# θ5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer (or pins its bytes/rows); the default's
# core legend is pinned by test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_NO_CALLER_HOP
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
unset RIPWIRE_NO_CALLER_RANGE   # R16c pins a --callers row that carries the e= range: an exported kill switch must not drop it
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "forcallerhopcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
verdict(){ if [ "$1" -eq 0 ]; then ok "$2"; else no "$3"; fi; }   # rc, the PASS line, the FAIL line

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forcallerhopcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
cd "$ROOT"
FC="test/forcallerhopfix/c"
FX="test/forcallerhopfix/cpp"
[ -f "$FC/server.c" ] && [ -f "$FX/widget.cc" ] || { echo "fixture test/forcallerhopfix missing"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"

run(){ local dir="$1"; shift; "$BIN" "$dir" --no-cache "$@" 2>/dev/null; }
hop(){ python3 - "$1" <<'PY'
import re, sys
t = open(sys.argv[1], encoding="utf-8", errors="replace").read()
m = re.search(r'<callers [^>]*>.*?</callers>', t, re.S)
print(m.group(0) if m else "")
PY
}
# ANSWER-GRADE (src/answergrade.h): the arms below pin the hop's rows, counts and byte isolation, not the report-only grade, so they
# read the answer MINUS it (test/lib/ungrade.py: the --answer-grade=off bytes); P4 still reads the graded answer (set= defined).
# Proof: this gate passes with RIPWIRE_ANSWER_GRADE=0 too.
UG="$ROOT/test/lib/ungrade.py"
strip(){ python3 - "$1" "$ROOT/test/lib" <<'PY'
import re, sys
sys.path.insert(0, sys.argv[2]); from ungrade import ungrade
t = ungrade(open(sys.argv[1], encoding="utf-8", errors="replace").read())
t = re.sub(r'<callers [^>]*>.*?</callers>', '', t, flags=re.S)
t = re.sub(r'; callers of=:.*?next=(?: lists)? the (?:whole caller )?radius', '', t, flags=re.S)
t = re.sub(r' est_tokens="\d+"', '', t)
sys.stdout.write(t)
PY
}
est(){ grep -o ' est_tokens="[0-9]*"' "$1" | head -1 | grep -o '[0-9][0-9]*'; }

# ── P1 ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
run "$FC" --for=start_server >"$TMP/p1"
H1="$( hop "$TMP/p1" )"
if [ -s "$TMP/p1" ] && grep -q 'route="name-exact(' "$TMP/p1"; then ok "(P1pre) --for=start_server routes name-exact"; else no "(P1pre) --for=start_server did not route name-exact — the fixture proves nothing"; fi
case "$H1" in
    *'n="connect_client" p="client.c:3" sites_at="5"'*'next="--impact=start_server"'*|*'next="--impact=start_server"'*'n="connect_client" p="client.c:3" sites_at="5"'*) ok "(P1a) connect_client is a caller row with its call site" ;;
    *) no "(P1a) no connect_client caller row p=client.c:3 with sites_at=5: [$H1]" ;;
esac
printf '%s' "$H1" | grep -q 'n="run_client" p="client.c:8" sites_at="13"'; verdict $? "(P1b) run_client is a caller row" "(P1b) no run_client caller row: [$H1]"
printf '%s' "$H1" | grep -q '<s t="fn" n="main" p="main.c:3" d="2"/>'; verdict $? "(P1c) main is the d=2 row" "(P1c) main is not a d=2 row: [$H1]"
printf '%s' "$H1" | python3 "$UG" | grep -q '<callers of="start_server" shown="2" total="2" capped="0" d2="1" shown_d2="1" d2_capped="0" next="--impact=start_server">'; verdict $? "(P1d) the element's counts and next=" "(P1d) the element's open tag: [${H1%%>*}>]"
! printf '%s' "$H1" | grep -q 'n="listen_socket"'; verdict $? "(P1e) no callee in the caller rows" "(P1e) a CALLEE (listen_socket) rode as a caller"
# placement: after the tail, before the bodies
python3 - "$TMP/p1" <<'PY'
import sys; t = open(sys.argv[1]).read(); c = t.find("<callers "); b = t.find("<bodies "); tl = t.find("</tail>")
sys.exit(0 if 0 <= tl < c < b else 1)
PY
verdict $? "(P1f) <callers> sits after <tail> and before <bodies>" "(P1f) <callers> is not between <tail> and <bodies>"

# ── P2: the fan ──────────────────────────────────────────────────────────────────────────────────────────────────────────────
run "$FC" --for=fan_target >"$TMP/p2"
H2="$( hop "$TMP/p2" )"
printf '%s' "$H2" | python3 "$UG" | grep -q '<callers of="fan_target" shown="16" total="20" capped="1" next="--impact=fan_target">'; verdict $? "(P2) 20 callers: shown=16 total=20 capped=1, next= serves the rest" "(P2) the fan's open tag: [${H2%%>*}>]"
n2="$( printf '%s' "$H2" | grep -o '<s ' | wc -l | tr -d ' ' )"
[ "$n2" = "16" ]; verdict $? "(P2b) exactly 16 rows printed" "(P2b) $n2 rows printed, expected 16"

# ── P3: entity identity — a same-named method of ANOTHER class is a different function ─────────────────────────────────────
run "$FX" --for=Repaint >"$TMP/p3"
H3="$( hop "$TMP/p3" )"
printf '%s' "$H3" | grep -q '<callers of="Canvas::Repaint" shown="1" total="1"' && printf '%s' "$H3" | grep -q 'n="RefreshCanvas" p="canvas.cc:10" sites_at="12"'; verdict $? "(P3a) a C++ method (Canvas::Repaint): its caller RefreshCanvas rides, of= qualified" "(P3a) Canvas::Repaint's hop: [$H3]"
run "$FX" --for=Draw >"$TMP/p3d"
if grep -q 'route="name-exact(Draw)' "$TMP/p3d" && [ "$( grep -o '<b t="method"' "$TMP/p3d" | wc -l | tr -d ' ' )" = "2" ]; then
    ! grep -q '<callers ' "$TMP/p3d"; verdict $? "(P3b) two same-named methods of two classes are not ONE function: no hop" "(P3b) --for=Draw bodies Widget::Draw AND Gadget::Draw (two functions) yet a hop rode"
else
    no "(P3b-pre) --for=Draw no longer bodies the two Draw methods — re-author the arm"
fi
# ── P8: the by-name hedge, as the callers verb decides it ──────────────────────────────────────────────────────────────────────
run "test/forcallerhopfix/py" --for=handle_job >"$TMP/p8"
H8="$( hop "$TMP/p8" )"
printf '%s' "$H8" | grep -q 'n="dispatch_jobs" p="worker.py:6" via="name" sites_at="8"'; verdict $? "(P8) a receiver-unproven caller carries via=\"name\"" "(P8) the by-name caller row: [$H8]"

# ── P4: legend coverage, both dialects ───────────────────────────────────────────────────────────────────────────────────────
run "$FC" --for=start_server --legend=full >"$TMP/p4f"
for f in "$TMP/p1" "$TMP/p4f"; do
    python3 - "$f" "$ROOT/test/lib" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
# ANSWER-GRADE: a page carrying the 1 KiB core legend (θ5: its definitions stop at paging and acting) defines the report-only grade
# one pointer away (CLAUDE.md G4), so there this arm judges the hop minus it; the full legend (p4f) is judged as served, grade included
if "FULL LEGEND (every definition)" in t:
    sys.path.insert(0, sys.argv[2]); from ungrade import ungrade; t = ungrade(t)
leg = " ".join(re.findall(r'<!--(.*?)-->', t, re.S))
m = re.search(r'(; callers of=:.*?)(?:;|$)', leg, re.S)
if not m or "<callers " not in t: sys.exit(1)
clause = leg[leg.find("; callers of="):]
el = re.search(r'<callers [^>]*>.*?</callers>', t, re.S).group(0)
names = set(re.findall(r'\s(\w+)="', el))
missing = [a for a in names if not re.search(r'(?<![\w])' + a + r'=', clause)]
sys.exit(1 if missing else 0)
PY
    verdict $? "(P4) $(basename "$f"): the clause rides and defines every attribute of <callers> and its rows" "(P4) $(basename "$f"): clause missing or an attribute undefined"
done
run "$FC" --for=g_backlog_limit >"$TMP/n1v"
! grep -q '; callers of=' "$TMP/n1v"; verdict $? "(P4n) no clause on an answer without the hop" "(P4n) the clause rode without the element"

# ── P5 / P6: prefix identity and pricing ─────────────────────────────────────────────────────────────────────────────────────
for lg in compact full; do
    run "$FC" --for=start_server --legend=$lg >"$TMP/on.$lg"
    RIPWIRE_NO_CALLER_HOP=1 run "$FC" --for=start_server --legend=$lg >"$TMP/off.$lg"
    strip "$TMP/on.$lg" >"$TMP/on.s"; strip "$TMP/off.$lg" >"$TMP/off.s"
    if [ -s "$TMP/off.s" ] && cmp -s "$TMP/on.s" "$TMP/off.s"; then ok "(P5) $lg: the answer minus the hop equals RIPWIRE_NO_CALLER_HOP=1"; else no "(P5) $lg: the hop changed bytes outside itself"; fi
done
e1="$( est "$TMP/on.compact" )"; e0="$( est "$TMP/off.compact" )"
if [ -n "$e1" ] && [ -n "$e0" ] && [ "$e1" -gt "$e0" ]; then ok "(P6) est_tokens prices the hop ($e0 -> $e1)"; else no "(P6) est_tokens did not grow: off=$e0 on=$e1"; fi

# ── P7: next= pasted ─────────────────────────────────────────────────────────────────────────────────────────────────────────
run "$FC" --impact=start_server >"$TMP/p7"
if grep -q 'n="connect_client"' "$TMP/p7" && grep -q 'n="run_client"' "$TMP/p7" && grep -q 'n="main"' "$TMP/p7"; then ok "(P7) next=--impact=start_server lists every caller"; else no "(P7) the next= call does not list every caller"; fi

# ── N1: near misses ──────────────────────────────────────────────────────────────────────────────────────────────────────────
run "$FC" --for=ServerConfig >"$TMP/n1s"
for f in n1s n1v; do
    if [ -s "$TMP/$f" ] && ! grep -q '<callers ' "$TMP/$f"; then ok "(N1) no hop: $f"; else no "(N1) a hop rode (or no answer): $f"; fi
done
run "$FC" --for="how does the client start the server and listen on a socket" >"$TMP/n1c"
if [ -s "$TMP/n1c" ] && ! grep -q '<callers ' "$TMP/n1c"; then ok "(N1c) no hop on a conceptual question"; else no "(N1c) a hop rode on a conceptual question"; fi

# ── N2: postures that never carry it ─────────────────────────────────────────────────────────────────────────────────────────
for extra in --json --signatures-only --detail=1; do
    run "$FC" --for=start_server "$extra" >"$TMP/n2.on"
    RIPWIRE_NO_CALLER_HOP=1 run "$FC" --for=start_server "$extra" >"$TMP/n2.off"
    if [ -s "$TMP/n2.on" ] && cmp -s "$TMP/n2.on" "$TMP/n2.off" && ! grep -q '<callers \|"callers"' "$TMP/n2.on"; then ok "(N2) $extra: no hop, byte-identical"; else no "(N2) $extra: a hop rode or bytes moved"; fi
done
# (N2t) TOKEN-BUDGET-MONOTONE (rule 4, 2026-11-14): --token-budget no longer switches the posture (it used to drop the hop with it); a
# budget the answer fits returns the unbudgeted answer byte for byte, the hop as it is there
run "$FC" --for=start_server --token-budget=3000 >"$TMP/n2t.on" || no "(N2t) the budgeted run exited $?"; run "$FC" --for=start_server >"$TMP/n2t.off" || no "(N2t) the unbudgeted run exited $?"
if [ -s "$TMP/n2t.on" ] && cmp -s "$TMP/n2t.on" "$TMP/n2t.off"; then ok "(N2t) --token-budget=3000: the unbudgeted answer byte for byte"; else no "(N2t) --token-budget=3000 is not the unbudgeted answer"; fi

# ── FIX ROUND 1 (rv-mf1-nx B1-B3): exact or no row — the block fires only when the callers verb's own resolution of the name is
#    ONE function (one def group, one kind). [P] arms are RED on df6952a7 (they printed a block the verb's rows contradict) ──────────────
for case in "ovl:Emit:B1 a C++ free-function overload set (lg::Emit(int) + lg::Emit(const char*))" \
            "ovlm:Draw:B1 a C++ method overload set (Shape::Draw() + Shape::Draw(int))" \
            "cstatic:tidy_buffer:B2 two same-named statics in two files" \
            "cvar:probe_stat:B2 a function beside a same-named struct (cross_kind)"; do
    d="${case%%:*}"; rest="${case#*:}"; q="${rest%%:*}"; why="${rest#*:}"
    run "test/forcallerhopfix/$d" --for="$q" >"$TMP/fx.$d"
    if [ -s "$TMP/fx.$d" ] && grep -q "route=\"name-exact($q)" "$TMP/fx.$d"; then
        ! grep -q '<callers ' "$TMP/fx.$d"; verdict $? "(F1:$d) $why: no <callers> block (the verb splits or hedges it)" "(F1:$d) $why: a <callers> block rode: [$( hop "$TMP/fx.$d" | head -c 300 )]"
    else
        no "(F1:$d-pre) --for=$q did not route name-exact — the fixture proves nothing"
    fi
done
# the verb itself confirms each one is ambiguous (the arm's premise: --callers prints a def split or cross_kind)
run "test/forcallerhopfix/ovl" --callers=Emit >"$TMP/c.ovl"
grep -q 'of_def="' "$TMP/c.ovl"; verdict $? "(F1p:ovl) --callers=Emit splits the rows by def (of_def=)" "(F1p:ovl) --callers=Emit has no of_def= — the premise moved"
run "test/forcallerhopfix/cvar" --callers=probe_stat >"$TMP/c.cvar"
grep -q 'cross_kind=' "$TMP/c.cvar"; verdict $? "(F1p:cvar) --callers=probe_stat discloses cross_kind=" "(F1p:cvar) --callers=probe_stat has no cross_kind= — the premise moved"
run "test/forcallerhopfix/cstatic" --callers=tidy_buffer >"$TMP/c.cstatic"
grep -q 'defs="2" count="2"' "$TMP/c.cstatic"; verdict $? "(F1p:cstatic) --callers=tidy_buffer prints BOTH statics' callers (defs=2 count=2)" "(F1p:cstatic) --callers=tidy_buffer is no longer defs=2 count=2 — the premise moved"
# recall control [G]: a function that is declared in a header and defined in a .cc (decl + def = ONE function) still gets the block,
# and its counts are the callers verb's
run "test/forcallerhopfix/ovl" --for=Flush >"$TMP/f1.on"
HF="$( hop "$TMP/f1.on" )"
case "$HF" in
    '<callers of="lg::Flush" shown="1" total="1"'*'n="Done"'*) ok "(F1r) recall control: a declared-and-defined function (lg::Flush) keeps its block" ;;
    *) no "(F1r) lg::Flush lost its block: [$HF]" ;;
esac
run "test/forcallerhopfix/ovl" --callers=Flush >"$TMP/f1.c"
grep -q 'count="1"' "$TMP/f1.c" && grep -q 'n="Done"' "$TMP/f1.c"; verdict $? "(F1r2) the hop's total= equals what --callers=Flush prints (1: Done)" "(F1r2) --callers=Flush disagrees with the hop"
# the unfolded-declaration shape (ninja DepsLog::Recompact): the verb prints a <def> table (defs=2) because the in-class declaration spells
# std::string where the definition spells string, yet EVERY row is of_def="1" — the declaration is no second function, so the block rides
run "test/forcallerhopfix/declpair" --callers=DepsLog::Recompact >"$TMP/dp.c"
if grep -q 'defs="2"' "$TMP/dp.c" && grep -q 'bodyless="1"' "$TMP/dp.c" && grep -q 'n="OpenLog"[^>]*of_def="1"' "$TMP/dp.c"; then ok "(F1p:declpair) the verb prints a def table (defs=2, the declaration bodyless) with the caller on def 1"; else no "(F1p:declpair) the premise moved: [$( sed 's/<!--.*-->//' "$TMP/dp.c" | head -c 400 )]"; fi
run "test/forcallerhopfix/declpair" --for=Recompact >"$TMP/dp.f"
HD="$( hop "$TMP/dp.f" )"
case "$HD" in
    '<callers of="DepsLog::Recompact" shown="1" total="1"'*'n="OpenLog"'*) ok "(F1d) recall control: a bodied function beside an unfolded bodyless declaration no row ties to keeps its block (total= the verb's count)" ;;
    *) no "(F1d) the declpair function lost its block: [$HD]" ;;
esac
# ── B3: the d=2 row carries the by-name hedge its own callers row carries ──────────────────────────────────────────────────────
run "test/forcallerhopfix/d2via" --for=post_entry >"$TMP/b3"
H3b="$( hop "$TMP/b3" )"
printf '%s' "$H3b" | grep -q '<s t="fn" n="driver" p="m.py:11" d="2" via="name"/>'; verdict $? "(B3a) the d=2 row driver carries via=\"name\" (c.submit(None): receiver unproven)" "(B3a) the d=2 driver row has no via=name: [$H3b]"
run "test/forcallerhopfix/d2via" --callers=Client::submit >"$TMP/b3c"
grep -q 'n="driver"[^>]*via="name"' "$TMP/b3c"; verdict $? "(B3b) the callers verb's own row for that edge is via=\"name\" (the hop says what the verb says)" "(B3b) --callers=Client::submit does not hedge driver — the premise moved"
# train 33 (QUALNAME-1): the first-hop row prints n="Client.submit" (owner folded, no sc=), so the negative reads THAT row and first
# proves it is there — a bare n="submit" no longer exists to be absent (a respelled row disarms a `! grep` silently)
if printf '%s' "$H3b" | grep -q '<s t="fn" n="Client.submit" p="m.py:7"'; then
    printf '%s' "$H3b" | grep -q 'n="Client.submit"[^>]*via=' ; [ $? -ne 0 ]; verdict $? "(B3c) the proven first-hop row (Client.submit -> post_entry, typed receiver) has no via=" "(B3c) the first-hop row Client.submit carries a hedge: [$H3b]"
else
    no "(B3c-pre) the first-hop row n=\"Client.submit\" p=\"m.py:7\" is missing — the negative would pass vacuously: [$H3b]"
fi

# ── V1: D2-VIA-INHERIT — a d=2 row inherits a by-name first hop (src/forcallerhop.h callerHopSecondNameOnly) ──────────────────
# Per language: the first-hop rows' hedges are the premise (name_hop via="name", proven_hop and the relay method unhedged), then
# the three d=2 shapes. Every row is matched whole, so a respelled or missing row fails instead of passing a negative vacuously.
FV="test/forcallerhopfix/d2inherit"
v1(){   # lang, --for subject, then "row|want" pairs: want = via (must carry via="name") or bare (must not); "@2" after it = a d="2" row
    local lang="$1" subj="$2"; shift 2
    run "$FV/$lang" --for="$subj" >"$TMP/v1.$lang"; local rc=$?
    [ "$rc" -eq 0 ] && [ -s "$TMP/v1.$lang" ] || { no "(V1-pre) $lang: --for=$subj failed (rc=$rc) or printed nothing"; return; }
    local H; H="$( hop "$TMP/v1.$lang" )"
    [ -n "$H" ] || { no "(V1-pre) $lang: no <callers> block for --for=$subj"; return; }
    local pair row want got depth rowre
    for pair in "$@"; do
        row="${pair%|*}"; want="${pair##*|}"; depth=1
        case "$want" in *@2) depth=2; want="${want%@2}" ;; esac
        rowre="$( printf '%s' "$row" | sed 's/[][\.*^$/]/\\&/g' )"   # the row name is a literal: Svc.relay must not match SvcXrelay
        got="$( printf '%s' "$H" | grep -o "<s [^>]*n=\"$rowre\"[^>]*/>" )"
        if [ -z "$got" ]; then no "(V1-pre) $lang: row n=\"$row\" missing: [$H]"; continue; fi
        if [ "$depth" = 2 ]; then case "$got" in *' d="2"'*) ;; *) no "(V1) $lang: $row is not a d=2 row: [$got]"; continue ;; esac
        else case "$got" in *' d="'*) no "(V1) $lang: $row is not a first-hop row: [$got]"; continue ;; esac; fi
        case "$want:$got" in
            via:*' via="name"'*)  ok "(V1) $lang: $row (d=$depth) carries via=\"name\"" ;;
            bare:*' via='*)       no "(V1) $lang: $row is hedged but has a proven path: [$got]" ;;
            bare:*)               ok "(V1) $lang: $row (d=$depth) is unhedged (a proven path)" ;;
            *)                    no "(V1) $lang: $row has no via=\"name\": [$got]" ;;
        esac
    done
}
v1 py post_entry 'name_hop|via' 'proven_hop|bare' 'Svc.relay|bare' 'only_by_name|via@2' 'both_paths|bare@2' 'by_name_edge|via@2' 'crossed|via@2'
v1 rs post_entry 'name_hop|via' 'proven_hop|bare' 'Svc::relay|bare' 'only_by_name|via@2' 'both_paths|bare@2' 'by_name_edge|via@2'
v1 ts postEntry 'nameHop|via' 'provenHop|bare' 'Svc.relay|bare' 'onlyByName|via@2' 'bothPaths|bare@2' 'byNameEdge|via@2'
v1 cpp PostEntry 'NameHop|via' 'ProvenHop|bare' 'Svc::Relay|bare' 'OnlyByName|via@2' 'BothPaths|bare@2' 'ByNameEdge|via@2'
# (e) the cap: h01 is by name and shown, zz_hidden is proven and ranked 17th (hidden); reach_both calls both, so its proven path
# runs through the hidden row. The premise lines fail when the fixture stops capping (the bare arm would then pass vacuously).
v1 pycap post_entry 'h01|via' 'reach_both|bare@2'
H1e="$( hop "$TMP/v1.pycap" )"
case "$H1e" in
    *' shown="16" total="17" '*) ok "(V1e-pre) the first hop is capped (shown=16 of total=17)" ;;
    *) no "(V1e-pre) the first hop is not capped at 16 of 17: [${H1e%%>*}>]" ;;
esac
printf '%s' "$H1e" | grep -q 'n="zz_hidden"'; [ $? -ne 0 ]; verdict $? "(V1e-pre) zz_hidden (the proven first hop) is hidden by the cap" "(V1e-pre) zz_hidden is shown — the path no longer runs through a hidden row"

# ── Q1 (train 33, MF1-NX x QUALNAME-1): a hop row names a caller exactly as the callers verb does ───────────────────────────────
# Every first-hop <s> of the block has the identical n= and p= in `--callers=<of=>`'s own rows, and a member whose owner the index
# defines folds sc= into n= (serialize.h sigRowHead's rule). [P] on the composed head before forcallerhop.h used qualifiedMemberName.
parity(){ python3 - "$1" "$2" <<'PY'
import re, sys
hop = open(sys.argv[1], encoding="utf-8", errors="replace").read()
cal = open(sys.argv[2], encoding="utf-8", errors="replace").read()
m = re.search(r'<callers of="[^"]*"[^>]*>(.*?)</callers>', hop, re.S)
if not m: print("no hop block"); sys.exit(1)
first = [r for r in re.findall(r'<s [^>]*/>', m.group(1)) if ' d="2"' not in r]
key = lambda r: ( re.search(r' n="([^"]*)"', r).group(1), re.search(r' p="([^"]*)"', r).group(1) )
verb = { key(r) for r in re.findall(r'<s [^>]*/>', cal) if ' n="' in r and ' p="' in r }
miss = [key(r) for r in first if key(r) not in verb]
if not first or miss: print("rows=%d missing=%s" % (len(first), miss)); sys.exit(1)
PY
}
for q in "b3:test/forcallerhopfix/d2via:Ledger::post_entry" "p1:$FC:start_server" "p3:$FX:Canvas::Repaint"; do
    f="${q%%:*}"; rest="${q#*:}"; dir="${rest%%:*}"; of="${rest#*:}"
    grep -q "<callers of=\"$of\"" "$TMP/$f" || { no "(Q1-pre) $f: the hop block is not of=\"$of\" — re-author the arm"; continue; }
    run "$dir" --callers="$of" >"$TMP/q1.$f"
    out="$( parity "$TMP/$f" "$TMP/q1.$f" )"; verdict $? "(Q1) $f: every first-hop row's n= and p= equal --callers=$of's own row" "(Q1) $f: a hop row differs from --callers=$of: $out"
done
printf '%s' "$H3b" | grep -q '<s t="fn" n="Client.submit" p="m.py:7" sites_at="8"/>'; verdict $? "(Q1b) a member caller folds its owner into n= and prints no sc=" "(Q1b) the Client.submit hop row is not n=\"Client.submit\" without sc=: [$H3b]"

# ── R: UPWARD-2HOP, the ranked seed (forcallerhop.h forRankedCallerHopTargets; [P] arms RED on the train-40 binary 5163ffbdb) ──
FR="test/forcallerhopfix/rank"
# ── V2: the inherited-hedge rule rides in all six legend clauses (named, ranked, subject x compact, full) ───────────────────────────
# Each answer must carry its element (so the arm cannot pass on an answer without the hop), and the clause that defines it must say the rule.
RULE='via=name if every path has a by-name hop'
v2(){   # label, file, element prefix, clause head
    local label="$1" f="$2" el="$3" head="$4"
    grep -q "$el" "$f" || { no "(V2-pre) $label: no $el element in the answer"; return; }
    python3 - "$f" "$head" "$RULE" <<'PY'
import re, sys
t = open(sys.argv[1], encoding="utf-8", errors="replace").read()
legend = " ".join(re.findall(r'<!--(.*?)-->', t, re.S))
i = legend.find(sys.argv[2])
sys.exit(0 if i >= 0 and sys.argv[3] in legend[i:] else 1)
PY
    verdict $? "(V2) $label: the clause carries the inherited-hedge rule" "(V2) $label: the legend clause '$head' does not say '$RULE'"
}
mkdir -p "$TMP/v2subj"
printf 'def prepare_setup_platform(x):\n    return x\n\n\ndef caller_a(y):\n    return prepare_setup_platform(y)\n\n\ndef caller_b(y):\n    return prepare_setup_platform(y + 1)\n' >"$TMP/v2subj/m.py"
for i in 1 2 3 4 5 6; do printf 'def zznope_%s(a):\n    return a\n' "$i" >"$TMP/v2subj/z$i.py"; done
for lg in compact full; do
    run "$FC" --for=start_server --legend=$lg >"$TMP/v2n.$lg"
    v2 "named, $lg" "$TMP/v2n.$lg" '<callers of="start_server"' '; callers of=:'
    run "$FR" --for="dependency cycle error" --legend=$lg >"$TMP/v2r.$lg"
    v2 "ranked, $lg" "$TMP/v2r.$lg" '<callers by="rank"' '; callers by=rank of=:'
    run "$TMP/v2subj" --for="prepare_setup_platform zznope sturdy" --legend=$lg >"$TMP/v2s.$lg"
    v2 "subject, $lg" "$TMP/v2s.$lg" '<callers by="subject"' '; callers by=subject of=:'
done
# the arm is red when the clause lacks the rule: the same answer with the rule struck out
sed "s/$RULE/(rule struck)/g" "$TMP/v2n.full" >"$TMP/v2x.full"
if ( v2 "negative control" "$TMP/v2x.full" '<callers of="start_server"' '; callers of=:' ) 2>&1 | grep -q '^  FAIL  (V2) negative control'; then ok "(V2n) the legend arm goes red on an answer whose clause lost the rule"; else no "(V2n) the legend arm stayed green on a clause without the rule"; fi

[ -f "$FR/graph.c" ] || { no "(R-pre) fixture $FR missing"; }
run "$FR" --for="dependency cycle error" >"$TMP/r1"
run "$FR" --for="dependency cycle error" --legend=full >"$TMP/r1f"
R1="$( hop "$TMP/r1" )"
if grep -q 'route="subtoken+body' "$TMP/r1" && grep -q '<d [^>]*n="verify_dag"[^>]*r="1"' "$TMP/r1"; then ok "(R1pre) the error task routes subtoken+body with verify_dag at r=1"; else no "(R1pre) the fixture does not rank verify_dag r=1 on a ranked route — the arm proves nothing"; fi
printf '%s' "$R1" | python3 -c '
import re, sys
x = sys.stdin.read()
ok = x.startswith("<callers by=\"rank\" of=\"verify_dag\" shown=\"1\" total=\"1\"") and re.search(r"<s t=\"fn\" n=\"recompute_node\" p=\"graph.c:\d+\" sites_at=", x) \
     and re.search(r"n=\"recompute_dirty\"[^>]* d=\"2\"", x) and re.search(r"n=\"recompute_edges\"[^>]* d=\"2\"", x) and "next=\"--impact=verify_dag\"" in x
sys.exit(0 if ok else 1)'
verdict $? "(R1) an error task's r=1 narrow-funnel function carries <callers by=\"rank\">: recompute_node, then recompute_dirty / recompute_edges at d=2" "(R1) the ranked hop is missing or wrong: [$R1]"
for f in r1 r1f; do
    python3 - "$TMP/$f" <<'PY'
import re, sys
t = open(sys.argv[1], encoding="utf-8", errors="replace").read()
m = re.search(r'<callers by="rank"[^>]*>.*?</callers>', t, re.S)
if not m: sys.exit(1)
legend = "".join(re.findall(r'<!--(.*?)-->', t, re.S))
i = legend.find("; callers by=rank of=:")
if i < 0 or "; callers of=: the route named" in legend: sys.exit(2)
clause = legend[i:]
names = set(re.findall(r'\s([a-z_0-9]+)="', m.group(0)))
miss = [n for n in names if not re.search(r'(?<![a-z_0-9])' + n + '=', clause)]
sys.exit(3 if miss else 0)
PY
    verdict $? "(R2) $f: the ranked clause rides (not the named one) and defines every attribute the element carries" "(R2) $f: the ranked clause is missing, the named clause rode, or an attribute is undefined"
done
run "$FR" --for="manifest syntax error" >"$TMP/r3"
R3="$( hop "$TMP/r3" )"
if grep -q '<d [^>]*n="parse_manifest"[^>]*in="4"[^>]*r="1"' "$TMP/r3" && printf '%s' "$R3" | grep -q '^<callers by="rank" of="load_one" '; then ok "(R3) a 4-caller r=1 function is skipped; the next r=1..3 narrow funnel (load_one, r=2) is the seed"; else no "(R3) the wide r=1 function was not skipped for r=2: [$R3]"; fi
run "$FR" --for="lockfile release error" >"$TMP/r4"
if [ -s "$TMP/r4" ] && grep -q '<d [^>]*n="release_lockfile"[^>]*r="1"' "$TMP/r4" && ! grep -q '<callers ' "$TMP/r4"; then ok "(R4) [G] every caller a test path: no ranked hop"; else no "(R4) a ranked hop rode although release_lockfile's only caller is a test (or the fixture moved)"; fi
run "$FR" --for="dependency cycle detection" >"$TMP/r5"
if [ -s "$TMP/r5" ] && grep -q '<d [^>]*n="verify_dag"[^>]*r="1"' "$TMP/r5" && ! grep -q '<callers ' "$TMP/r5"; then ok "(R5) [G] the same head without an error word: no ranked hop"; else no "(R5) a ranked hop rode on a task that names no error (or the fixture moved)"; fi
run "$FR" --for="socket timeout error" >"$TMP/r6"
if [ -s "$TMP/r6" ] && grep -q '<d [^>]*n="poll_socket_once"[^>]*in="1"[^>]*r="[4-9]"' "$TMP/r6" && ! grep -q '<callers ' "$TMP/r6"; then ok "(R6) [G] a narrow funnel below r=3: no ranked hop"; else no "(R6) a ranked hop rode for a row below r=3 (or the fixture moved)"; fi
for lg in compact full; do
    run "$FR" --for="dependency cycle error" --legend=$lg >"$TMP/r7on.$lg"; strip "$TMP/r7on.$lg" >"$TMP/r7on.s.$lg"
    python3 - "$TMP/r7on.s.$lg" <<'PY'
import re, sys
p = sys.argv[1]; t = open(p, encoding="utf-8").read()
t = re.sub(r'; callers by=rank of=:.*?next=(?: lists)? the (?:whole caller )?radius', '', t, flags=re.S)
open(p, "w", encoding="utf-8").write(t)
PY
    RIPWIRE_NO_CALLER_HOP=1 run "$FR" --for="dependency cycle error" --legend=$lg >"$TMP/r7off.$lg"; strip "$TMP/r7off.$lg" >"$TMP/r7off.s.$lg"
    if [ -s "$TMP/r7off.s.$lg" ] && cmp -s "$TMP/r7on.s.$lg" "$TMP/r7off.s.$lg" && ! grep -q '<callers ' "$TMP/r7off.$lg"; then ok "(R7) [G] $lg: the answer minus the ranked hop equals RIPWIRE_NO_CALLER_HOP=1"; else no "(R7) $lg: the ranked hop changed bytes outside itself (or the switch did not turn it off)"; fi
done
r8on="$( est "$TMP/r7on.compact" )"; r8off="$( est "$TMP/r7off.compact" )"
if [ -n "$r8on" ] && [ -n "$r8off" ] && [ "$r8on" -gt "$r8off" ]; then ok "(R8) est_tokens prices the ranked hop ($r8off -> $r8on)"; else no "(R8) est_tokens did not grow with the ranked hop (on=[$r8on] off=[$r8off])"; fi
for extra in --json --signatures-only; do
    run "$FR" --for="dependency cycle error" "$extra" >"$TMP/r9.on"
    RIPWIRE_NO_CALLER_HOP=1 run "$FR" --for="dependency cycle error" "$extra" >"$TMP/r9.off"
    if [ -s "$TMP/r9.on" ] && cmp -s "$TMP/r9.on" "$TMP/r9.off"; then ok "(R9) [G] $extra: no ranked hop, byte-identical to the hop-off answer"; else no "(R9) $extra: the ranked hop changed the answer"; fi
done
# (R9t) TOKEN-BUDGET-MONOTONE (rule 4, 2026-11-14): a budget the answer fits returns the unbudgeted answer (ranked hop included) byte for byte
run "$FR" --for="dependency cycle error" --token-budget=3000 >"$TMP/r9t.on" || no "(R9t) the budgeted run exited $?"; run "$FR" --for="dependency cycle error" >"$TMP/r9t.off" || no "(R9t) the unbudgeted run exited $?"
if [ -s "$TMP/r9t.on" ] && cmp -s "$TMP/r9t.on" "$TMP/r9t.off"; then ok "(R9t) [G] --token-budget=3000: the unbudgeted answer byte for byte"; else no "(R9t) --token-budget=3000 is not the unbudgeted answer"; fi
run "$FR" --callers=verify_dag >"$TMP/r10"
python3 - "$TMP/r1" "$TMP/r10" <<'PY'
import re, sys
hop = re.search(r'<callers by="rank"[^>]*>(.*?)</callers>', open(sys.argv[1]).read(), re.S)
cal = open(sys.argv[2]).read()
if not hop: sys.exit(1)
key = lambda r: (re.search(r' n="([^"]*)"', r).group(1), re.search(r' p="([^"]*)"', r).group(1))
first = [key(r) for r in re.findall(r'<s [^>]*/>', hop.group(1)) if ' d="2"' not in r]
verb = {key(r) for r in re.findall(r'<s [^>]*/>', cal) if ' n="' in r and ' p="' in r}
sys.exit(0 if first and all(k in verb for k in first) else 1)
PY
verdict $? "(R10) every first-hop row of the ranked hop is --callers=verify_dag's own row" "(R10) a ranked first-hop row differs from --callers=verify_dag"

# ── R11-R16: UPWARD-2HOP fix round 1 (rv-upward-2hop F1-F3, F5; the error-task matcher F4) ──────────────────────────────────────
# R11-R13 pin the task matcher: a WHOLE WORD of the language-neutral error vocabulary (or an error TYPE written as one identifier),
# not a substring, and not an EXPLANATION question. Each task rides the same fixture whose r=1 narrow funnel is verify_dag, so a
# missing hop is the matcher's verdict, never the route's (the premise is re-checked per task).
rk_hop(){   # $1 task -> prints "R" when verify_dag is r=1 on a ranked route, then "H" when the ranked hop rode
    run "$FR" --for="$1" >"$TMP/rk"
    grep -q 'route="subtoken+body' "$TMP/rk" && grep -q '<d [^>]*n="verify_dag"[^>]*r="1"' "$TMP/rk" && printf R
    grep -q '<callers by="rank" of="verify_dag"' "$TMP/rk" && printf H
    return 0
}
for w in panicked panic Traceback raises raise throws throw segfault crashed crash failing failed fail exception errors DependencyCycleError dependency_cycle_error ValueError IOException; do
    got="$( rk_hop "dependency cycle $w" )"
    [ "$got" = RH ]; verdict $? "(R11) [P] the task word '$w' is an error word: the ranked hop rides" "(R11) '$w' did not fire the ranked hop (got [$got], want RH)"
done
for w in failover throwaway terror ErrorKind raiser crashpad failsafe errorless; do
    got="$( rk_hop "dependency cycle $w" )"
    [ "$got" = R ]; verdict $? "(R12) [G] '$w' is not a whole error word: no ranked hop (kills a substring match)" "(R12) '$w' fired the ranked hop or left the premise (got [$got], want R)"
done
for q in "How does the dependency cycle error work?" "Explain the dependency cycle error" "Describe how a dependency cycle error is raised"; do
    got="$( rk_hop "$q" )"
    [ "$got" = R ]; verdict $? "(R13) [P] an explanation question gets no ranked hop: $q" "(R13) an explanation question fired (or left the premise): $q (got [$got], want R)"
done
got="$( rk_hop "Where is the dependency cycle error raised?" )"
[ "$got" = RH ]; verdict $? "(R13b) [G] a where-question whose r=1 row holds the message still rides" "(R13b) the where-question lost its hop (got [$got], want RH)"

# R14 F5: the seed is the narrow funnel whose OWN body holds a string literal with >= 2 task words (lookup_word: "command %d not
# found"), not the r=1 funnel that merely carries the words in its name (command_not_found_hook). Statement and question alike.
FW="test/forcallerhopfix/rankword"
for q in "command not found error" "Where is the command not found error raised?"; do
    run "$FW" --for="$q" >"$TMP/r14"
    if grep -q '<d [^>]*n="\(command_not_found_hook\|hook_user\)"[^>]*r="[12]"' "$TMP/r14" && grep -q '<d [^>]*n="lookup_word"[^>]*r="3"' "$TMP/r14"; then
        grep -q '<callers by="rank" of="lookup_word" ' "$TMP/r14"
        verdict $? "(R14) [P] the message-bearing r=3 row (lookup_word) is the seed over the r=1 row without one: $q" "(R14) the seed is not lookup_word for [$q]: [$( hop "$TMP/r14" | cut -c1-90 )]"
    else
        no "(R14pre) the rankword fixture no longer ranks a message-less row at r=1..2 and lookup_word r=3 for [$q]"
    fi
done
# R15 F5: with NO message-bearing row, a question gets no element (the fallback is for statements); the statement keeps today's seed (R3).
run "$FR" --for="manifest syntax error?" >"$TMP/r15"
if [ -s "$TMP/r15" ] && grep -q '<d [^>]*n="load_one"[^>]*r="2"' "$TMP/r15" && ! grep -q '<callers ' "$TMP/r15"; then ok "(R15) [P] a question with no message-bearing narrow funnel: no ranked hop"; else no "(R15) a question fell back to the first narrow funnel (or the fixture moved)"; fi
# R15b (CR 4408459921, harvest 463): a yes/no question opens with an auxiliary and may carry no `?`: it is a question all the same.
for q in "Did manifest syntax error" "Could manifest syntax error" "Should manifest syntax error" "Would manifest syntax error" "Was manifest syntax error" "Has manifest syntax error" "Have manifest syntax error" "Will manifest syntax error" "Were manifest syntax error"; do
    run "$FR" --for="$q" >"$TMP/r15b"
    if [ -s "$TMP/r15b" ] && grep -q '<d [^>]*n="load_one"[^>]*r="2"' "$TMP/r15b"; then
        ! grep -q '<callers ' "$TMP/r15b"; verdict $? "(R15b) [P] a question with no ? and no message-bearing narrow funnel: no ranked hop: $q" "(R15b) a ? -less question fell back to the first narrow funnel: $q"
    else
        no "(R15b-pre) the fixture no longer ranks load_one r=2 for [$q]"
    fi
done

# R16 F2: a seed whose only first-hop caller is a by-name match (a Go interface method, a Python duck-typed call) is skipped: its d=2
# rows would print unhedged under an unproven receiver. The callers verb prints that caller via="name" (premise).
for q in "rankgo:duplicate key error:memStore::Put" "rankpy:bad header error:HeaderParser::parse_header"; do
    d="${q%%:*}"; rest="${q#*:}"; t="${rest%%:*}"; of="${rest#*:}"
    run "test/forcallerhopfix/$d" --for="$t" >"$TMP/r16"
    run "test/forcallerhopfix/$d" --callers="$of" >"$TMP/r16c"
    if [ -s "$TMP/r16" ] && grep -q 'route="subtoken+body' "$TMP/r16" && grep -q ' via="name"' "$TMP/r16c"; then
        ! grep -q '<callers ' "$TMP/r16"; verdict $? "(R16) [P] $d: a seed whose only caller is by name alone carries no ranked hop" "(R16) $d: a ranked hop rode on a by-name-only caller"
    else
        no "(R16pre) $d: the fixture no longer routes ranked with a via=name caller"
    fi
done
# R16c (GO-DISPATCH): rankgo's Store embeds fmt.Stringer, so its method set is open and the arm above keeps its by-name caller.
# The CLOSED twin (the same file with the embed and its import removed) proves s.Put as a dispatch edge: the callers verb
# prints saveAll with no via=, and --for rides the ranked hop (saveAll, then Import and Sync at d=2). Red before the dispatch tier.
RGC="$TMP/rankgo_closed"; mkdir -p "$RGC"
python3 - test/forcallerhopfix/rankgo/store.go "$RGC/store.go" <<'PY'
import sys
s = open( sys.argv[1], encoding = "utf-8" ).read()
c = s.replace( "\tfmt.Stringer\n", "" ).replace( 'import (\n\t"errors"\n\t"fmt"\n)\n', 'import "errors"\n' )
open( sys.argv[2], "w", encoding = "utf-8" ).write( c )
sys.exit( 0 if c != s and "\tfmt.Stringer\n" not in c and '"fmt"' not in c else 1 )
PY
if [ $? = 0 ]; then
    run "$RGC" --callers=memStore::Put >"$TMP/r16cc"; run "$RGC" --for="duplicate key error" >"$TMP/r16cf"
    # counted, never a bare absence: the proven row (spelled as the verb prints it today), the hedged rows, the hop's saveAll row
    R16C_N="$( grep -c '<s t="fn" n="saveAll" p="store.go:31" e="36" sites_at=' "$TMP/r16cc" )"   # CALLER-RANGE: e= its closing line (the twin is 4 lines shorter)
    R16C_HEDGED="$( grep -c ' via="name"' "$TMP/r16cc" )"
    R16C_HOP="$( grep -c '<s [^>]*n="saveAll"' "$TMP/r16cf" )"
    if [ "$R16C_N" = 1 ] && [ "$R16C_HEDGED" = 0 ] && [ "$R16C_HOP" -ge 1 ] \
       && grep -q '<callers [^>]*of="memStore::Put"[^>]* d2="2"' "$TMP/r16cf"; then
        ok "(R16c) [P] rankgo closed twin: saveAll is a proven caller (1 row judged, 0 hedged) and --for rides the ranked hop (d2=2)"
    else
        no "(R16c) rankgo closed twin: proven saveAll rows=$R16C_N, via=name rows $R16C_HEDGED, hop saveAll rows $R16C_HOP, ranked hop $( grep -c '<callers ' "$TMP/r16cf" )"
    fi
else
    no "(R16c-pre) rankgo: the closed twin could not drop Store's fmt.Stringer embed"
fi

# ── X ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
python3 - "$TMP/p1" "$TMP/p4f" "$TMP/r1" "$TMP/r1f" <<'PY'
import re, sys
for p in sys.argv[1:]:
    for c in re.findall(r'<!--(.*?)-->', open(p).read(), re.S):
        if "--" in c: sys.exit(1)
PY
verdict $? "(X3) no -- inside a legend comment" "(X3) a legend comment holds --"
run "$FC" --for=start_server >"$TMP/x2"
cmp -s "$TMP/p1" "$TMP/x2"; verdict $? "(X1) deterministic" "(X1) two runs differ"
if command -v xmllint >/dev/null 2>&1; then
    for f in p1 p2 p3 p4f p8 b3 f1.on dp.f r1 r1f r3 v1.py v1.rs v1.ts v1.cpp v1.pycap; do xmllint --noout "$TMP/$f" 2>/dev/null; verdict $? "(X2) well-formed: $f" "(X2) xmllint rejects $f"; done
else
    printf '  SKIP  (X2) xmllint not installed\n'
fi

exit "$fail"
