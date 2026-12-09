#!/usr/bin/env bash
# notfoundexternalcheck.sh — NOTFOUND-EXTERNAL: a graph verb asked about a name that has no indexed definition and is
# IMPORTED from a module outside the indexed roots answers "external, imported from M" at once (selectorrefuse.h
# notFoundNear -> notFoundExternalOf): no working-tree rename probe (no git child) and no spelling near-miss. And when the
# rename probe does run, a tree the clean-tree record (worktreecleanrecord.h) proves unchanged against HEAD starts no git
# child either. --around on a not-found name prints the same not-found answer instead of nothing.
#
#   test/notfoundexternalcheck.sh [BIN]     # BIN defaults to $RIPWIRE_BIN, then build/ripwire
#
# The measured case (repo-study BRIEF-notfound-external.md, vllm-omni): `--callers=init_logger` waited 3-12 s on three git
# children and answered `did you mean 'init_worker'?`, while 624 files `from vllm.logger import init_logger`.
#
# Arm classes: [P] positive (RED on the parent binary), [N] near miss (no external claim), [C] control (the working-tree
# rename answer of completecheck 18m/Review M7 is unchanged), [M] mutation controls: RIPWIRE_TEST_NOTFOUND_MUTANT=noexternal
# (the external check dropped) and =probeclean (the probe re-enabled on a clean tree) must each turn a [P] arm red.
# Every RIPWIRE_STATS count is a parsed `ripwire: stats <verb> git_spawns=N` line; an arm that parsed none FAILs.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # the gate builds git repos: no inherited GIT_DIR/agent home may select another one
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
fail=0
# every verdict is an if/else: a failed write of a PASS line must never print FAIL for an arm that passed (gateexitcheck G2)
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
has(){ if grep -qF -- "$2" "$1"; then ok "$3"; else no "$3 — missing: $2"; fi; }
hasnt(){ if grep -qF -- "$2" "$1"; then no "$3 — present: $2"; else ok "$3"; fi; }

echo "notfoundexternalcheck: BIN=$BIN"
if [ ! -x "$BIN" ]; then echo "  FAIL  no ripwire binary at $BIN"; exit 1; fi
export TMPDIR="$DIR/tmp"; mkdir -p "$TMPDIR"   # the cache dir (and the clean-tree record) live outside every fixture tree
unset RIPWIRE_TEST_NOTFOUND_MUTANT RIPWIRE_NO_GITSTAMP_CACHE
gitseed(){ ( cd "$1" || exit 1; git init -q -b main . && git add -A \
    && git -c user.name=fx -c user.email=fx@example.invalid -c commit.gpgsign=false commit -qm seed ) >/dev/null 2>&1; }
# spawns FILE VERB -> sets n to the git_spawns count of FILE's stats line for VERB ("" when no such line parsed); counts parses
parsed=0
spawns(){ n="$( sed -n "s/^ripwire: stats $2 git_spawns=\([0-9][0-9]*\)\$/\1/p" "$1" | tail -1 )"; if [ -n "$n" ]; then parsed=$(( parsed + 1 )); fi; }
zero(){ spawns "$1" "$2"
    if [ -z "$n" ]; then no "$3 — no 'ripwire: stats $2 git_spawns=' line parsed"; elif [ "$n" -eq 0 ]; then ok "$3 (git_spawns=0)"; else no "$3 — git_spawns=$n"; fi; }

# ── the corpus ───────────────────────────────────────────────────────────────────────────────────────────────────────
# PY: 20 modules `from hostpkg.log import init_logger` (no hostpkg anywhere in the tree), one defines init_worker (the old
# wrong near-miss), one defines parse_user_record (the clean-tree probe's candidate), and three NEAR misses: a relative
# import of a name defined nowhere, an in-tree module's missing member, and a name nothing imports. A clean git repo.
PY="$DIR/py"; mkdir -p "$PY/app" "$PY/app/util"
for i in $( seq -w 1 20 ); do
    printf 'from hostpkg.log import init_logger\n\nlogger = init_logger(__name__)\n\n\ndef work_%s():\n    logger.info("w")\n    return %s\n' "$i" "$i" >"$PY/app/mod_$i.py"
done
printf 'def init_worker():\n    return 1\n\n\ndef parse_user_record(row):\n    return row\n' >"$PY/app/worker.py"
printf 'from .ghost import ghost_fn\nfrom app.util.helpers import helper_fn\n\n\ndef use():\n    return ghost_fn() + helper_fn()\n' >"$PY/app/near.py"
printf 'def other_helper():\n    return 2\n' >"$PY/app/util/helpers.py"
gitseed "$PY"
# TS: three files import a named export from a scoped package no file of the tree names
TS="$DIR/ts"; mkdir -p "$TS/src"
for f in a b c; do printf "import { initLogger } from '@hostco/log';\n\nexport function run_%s(): number {\n  initLogger('%s');\n  return 1;\n}\n" "$f" "$f" >"$TS/src/$f.ts"; done
printf 'export function initWorker(): number {\n  return 2;\n}\n' >"$TS/src/worker.ts"
gitseed "$TS"
# the warm snapshot's racy rule (warmsnap.h kRacySlackNs): no TREE is recorded while any file, directory or the git index is
# younger than 2 s before the recording crawl began, so a run right after the seed crawls again (git ls-files) on every
# call, however warm. Leave the window once, so the warm runs below record the tree and the counts are the verb's own.
sleep 3

run(){ local d="$1"; shift; RIPWIRE_STATS=1 "$BIN" "$d" "$@" >"$DIR/out" 2>"$DIR/err"; echo $?; }
# warm DIR SYM: two found-symbol runs (a cold crawl may leave a stat-stale index the next run refreshes), so the warm snapshot is recorded and later runs start no crawl child (a found --callers on a
# served snapshot starts none: the counts below are then the not-found path's own children)
warm(){ "$BIN" "$1" --callers="$2" >/dev/null 2>&1; "$BIN" "$1" --callers="$2" >/dev/null 2>&1; }
warm "$PY" init_worker; warm "$TS" initWorker
rc="$( run "$PY" --callers=init_worker )"; zero "$DIR/err" callers "[premise] a found symbol on the warm snapshot"

echo "[P] an imported-from-outside name answers external at once"
for v in callers callees impact; do
    rc="$( run "$PY" --$v=init_logger )"
    if [ "$rc" -eq 1 ]; then ok "[C-$v] exit status stays 1 (a refusal)"; else no "[C-$v] exit status $rc, expected 1"; fi
    has "$DIR/out" 'found="0"' "[C-$v] found=\"0\" stays"
    has "$DIR/out" 'external="1" module="hostpkg.log" imports="20"' "[P-$v] external=1 names the module and the 20 importing files"
    has "$DIR/out" "next=\"ripwire $PY HOST_ROOT --$v=init_logger\"" "[P-$v] next= adds the host root"
    hasnt "$DIR/out" 'near="' "[P-$v] no near= (an exact import beats a spelling guess)"
    hasnt "$DIR/err" 'did you mean' "[P-$v] stderr offers no near-miss"
    has "$DIR/err" "imported from 'hostpkg.log'" "[P-$v] stderr names the module"
    zero "$DIR/err" "$v" "[P-$v] no git child"
done
rc="$( run "$PY" --callers=init_logger --json )"
has "$DIR/out" '"external":true,"module":"hostpkg.log","imports":20' "[P-json] the JSON dialect carries the external fields"
if python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$DIR/out" 2>/dev/null; then ok "[P-json] one JSON object"; else no "[P-json] not one JSON object"; fi
rc="$( run "$PY" --callers=init_logger )"
if xmllint --noout "$DIR/out" 2>/dev/null; then ok "[P-xml] the answer is well-formed XML (one next= only)"; else no "[P-xml] not well-formed XML"; fi
has "$DIR/out" 'module=M: that outside module' "[P-legend] the answer's legend defines module="
has "$DIR/out" 'imports=N: the files that import of= from outside' "[P-legend] the answer's legend defines imports="
for q in --defs=init_logger --path=init_logger,work_01; do
    rc="$( run "$PY" "$q" )"
    has "$DIR/out" 'external="1" module="hostpkg.log"' "[P-${q%%=*}] $q answers external"
    if xmllint --noout "$DIR/out" 2>/dev/null; then ok "[P-${q%%=*}] well-formed XML"; else no "[P-${q%%=*}] not well-formed XML"; fi
done
rc="$( run "$PY" --uses=init_logger )"   # --uses lists the import sites and answered external="1" already: unchanged
has "$DIR/out" 'external="1"' "[C-uses] --uses keeps its own external=1 listing"
hasnt "$DIR/out" 'module="' "[C-uses] --uses lists sites, so it is not a not-found answer"

echo "[P] --around on a not-found name prints the not-found answer"
rc="$( run "$PY" --around=init_logger )"
if [ -s "$DIR/out" ]; then ok "[P-around] stdout is not empty ($( wc -c <"$DIR/out" | tr -d ' ' ) B)"; else no "[P-around] 0 bytes on stdout"; fi
has "$DIR/out" '<around schema="ripwire.around-miss/v1" of="init_logger" found="0" external="1"' "[P-around] the not-found answer, external"
if [ "$rc" -eq 1 ]; then ok "[C-around] exit status stays 1"; else no "[C-around] exit status $rc"; fi
rc="$( run "$PY" --around=init_logger --metrics --legend=compact )"   # the skill's own spelling (ripwire-before-you-build)
has "$DIR/out" 'external="1" module="hostpkg.log"' "[P-around-compact] --legend=compact keeps the not-found answer"
hasnt "$DIR/err" 'has no compact legend' "[P-around-compact] no 'rerun with --legend=full' refusal"
has "$DIR/out" 'module=M: that outside module' "[P-around-compact] the compact legend defines module="
rc="$( run "$PY" --around=zqNoSuchName )"
has "$DIR/out" '<around schema="ripwire.around-miss/v1" of="zqNoSuchName" found="0"' "[P-around] a plain miss answers found=0 too"
has "$DIR/err" 'ripwire: --around symbol not found: zqNoSuchName' "[C-around] stderr keeps its refusal line"

echo "[P] TS: a named import from a package no file names"
rc="$( run "$TS" --callers=initLogger )"
has "$DIR/out" 'external="1" module="@hostco/log" imports="3"' "[P-ts] external=1 from the scoped package"
hasnt "$DIR/err" 'did you mean' "[P-ts] no near-miss (initWorker)"
zero "$DIR/err" callers "[P-ts] no git child"

echo "[N] no external claim without an import from outside"
for s in ghost_fn helper_fn zqNoSuchName; do
    rc="$( run "$PY" --callers=$s )"
    hasnt "$DIR/out" 'external=' "[N-$s] no external= (relative import / in-tree module / imported nowhere)"
    has "$DIR/out" 'found="0"' "[N-$s] found=\"0\""
done
rc="$( run "$PY" --callers=app/mod_01.py:init_logger )"
hasnt "$DIR/out" 'external=' "[N-qualified] a file-qualified selector makes no external claim"

echo "[P] the clean-tree record: a probe over an unchanged tree starts no git child"
rc="$( run "$PY" --callers=parse_user_records --no-cache )"
cp "$DIR/out" "$DIR/clean1.out"
rc="$( run "$PY" --callers=parse_user_records )"   # records — or, when its `git diff` refreshed the index, the next one does
cp "$DIR/out" "$DIR/clean2.out"
rc="$( run "$PY" --callers=parse_user_records )"
rc="$( run "$PY" --callers=parse_user_records )"
zero "$DIR/err" callers "[P-clean] the second probe of the clean tree"
if cmp -s "$DIR/clean2.out" "$DIR/out" && cmp -s "$DIR/clean1.out" "$DIR/out"; then ok "[P-clean] the answer is byte-identical with and without the record"; else no "[P-clean] the answer moved"; fi
has "$DIR/out" 'near="parse_user_record"' "[C-clean] the spelling near-miss still answers"
rc="$( run "$PY" --callers=parse_user_records --no-cache )"
spawns "$DIR/err" callers
if [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "[C-clean] --no-cache reads no record (git_spawns=$n)"; else no "[C-clean] --no-cache served the record (git_spawns=${n:-none})"; fi

echo "[C] a rename in the working tree still answers near_renamed=1 (each change after a clean record)"
RN="$DIR/rn"; mkdir -p "$RN/app"
printf 'def load_user_config(path):\n    return path\n\n\ndef main():\n    return load_user_config("x")\n' >"$RN/app/cfg.py"
printf 'def unrelated():\n    return 0\n' >"$RN/app/other.py"
gitseed "$RN"
rn_case(){   # NAME: after the clean record, apply one change; the rename must be offered
    # the snapshot, then the clean-tree record: git's own `diff` may rewrite a stat-stale index during the first probe, and a
    # dependency that moved during a probe records nothing, so the second probe records. First leave the racy window of
    # the seed or of the previous case's reset (the sleep after the PY/TS seed above says why).
    sleep 3
    warm "$RN" main; rc="$( run "$RN" --callers=load_user_configs )"; rc="$( run "$RN" --callers=load_user_configs )"
    rc="$( run "$RN" --callers=load_user_configs )"
    zero "$DIR/err" callers "[C-$1] clean tree before the change"
    ( cd "$RN" || exit 1; eval "$2" ) >/dev/null 2>&1
    rc="$( run "$RN" --callers=load_user_config )"
    has "$DIR/out" 'near="load_config_for_user" near_renamed="1"' "[C-$1] the rename is offered"
    has "$DIR/err" "(renamed in the working tree: did you mean 'load_config_for_user'?)" "[C-$1] stderr names the rename first"
    ( cd "$RN" || exit 1; git reset -q --hard && git clean -qfd ) >/dev/null 2>&1
}
REN="sed -i.bak 's/load_user_config/load_config_for_user/g' app/cfg.py && rm -f app/cfg.py.bak"
rn_case edit "$REN"
rn_case stage "$REN && git add -A"
rn_case untracked "git rm -q --cached app/cfg.py && $REN"

echo "[I] a config that names 'include' only in a branch still records; a real include section still refuses (T5)"
# gitstampcache refused the clean-tree record for ANY config whose bytes held "include" — a branch named lane/include-target
# was enough — so every not-found probe in every checkout of such a repo asked git again. Probed from a LINKED WORKTREE, the
# shape agents work in (its config is the shared commondir one). The control: a real [include] section must still refuse.
INC="$DIR/inc"; mkdir -p "$INC/app"
printf 'def load_user_config(path):\n    return path\n' >"$INC/app/cfg.py"
gitseed "$INC"
( cd "$INC" && git branch lane/include-target && git config branch.lane/include-target.merge refs/heads/lane/include-target \
    && git worktree add -q "$DIR/inc-wt" -b wt ) >/dev/null 2>&1
INCWT="$DIR/inc-wt"
inc_probes(){   # DIR: the snapshot, then three not-found probes (the second records; the third is served by the record)
    sleep 3
    warm "$1" load_user_config; rc="$( run "$1" --callers=nope.py:load_user_configs )"; rc="$( run "$1" --callers=nope.py:load_user_configs )"
    rc="$( run "$1" --callers=nope.py:load_user_configs )"
}
if [ -d "$INCWT/app" ] && grep -q 'include-target' "$INC/.git/config"; then
    inc_probes "$INCWT"
    zero "$DIR/err" callers "[I-branch] a linked worktree whose config names lane/include-target is served by the clean-tree record"
    printf '[include]\n\tpath = extra.cfg\n' >>"$INC/.git/config"
    inc_probes "$INCWT"
    spawns "$DIR/err" callers
    if [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "[I-real] a real [include] section still refuses the record (git_spawns=$n)"
    else no "[I-real] a real [include] section no longer refuses the record (${n:-no stats line})"; fi
else
    no "[I] premise: the fixture worktree or its include-named branch was not created"
fi

echo "[M] mutation controls"
RIPWIRE_TEST_NOTFOUND_MUTANT=noexternal RIPWIRE_STATS=1 "$BIN" "$PY" --callers=init_logger >"$DIR/out" 2>"$DIR/err"
spawns "$DIR/err" callers
if ! grep -qF 'found="0"' "$DIR/out"; then no "[M-noexternal] the mutant printed no not-found answer to read"
elif grep -qF 'external="1"' "$DIR/out"; then no "[M-noexternal] the mutant still answered external"
else ok "[M-noexternal] dropping the external check loses the answer (git_spawns=${n:-none})"; fi
RIPWIRE_TEST_NOTFOUND_MUTANT=probeclean RIPWIRE_STATS=1 "$BIN" "$PY" --callers=parse_user_records >"$DIR/out" 2>"$DIR/err"
spawns "$DIR/err" callers
if [ -n "$n" ] && [ "$n" -gt 0 ]; then ok "[M-probeclean] re-enabling the probe on a clean tree spawns git again (git_spawns=$n)"; else no "[M-probeclean] the mutant spawned no git child (${n:-no stats line})"; fi

echo "[premise] stats lines parsed: $parsed"
if [ "$parsed" -ge 12 ]; then ok "[premise] $parsed stats lines parsed"; else no "[premise] only $parsed stats lines parsed (expected >= 12)"; fi
if [ "$fail" -eq 0 ]; then echo "notfoundexternalcheck: PASS"; else echo "notfoundexternalcheck: FAIL"; fi
exit "$fail"
