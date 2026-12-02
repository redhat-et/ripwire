#!/usr/bin/env bash
# historywalkcheck.sh — HISTORY-WALK-HANG: no git of ripwire's downloads on a partial clone, and no history walk runs past its budget
# (src/gitcmd.h NEVER DOWNLOAD, src/gitmine.h THE BUDGET). No network: the promisor is a local bare repository, built at runtime.
#
# In-sample large repositories are single-commit, so nothing else exercises a long or a partial history.
#
# Arms:
#   (P) a blobless clone of a bare repo (uploadpack.allowFilter): the fixture is live, a plain `git log -c --name-only` over a rename
#       really fetches. The history verbs (--for, --metrics, --exemplar, --cochange, --hotspots, --owners, --situ, --quality-delta)
#       then answer, and the clone's object count does not move and no promisor pack appears.
#   (O) the same, with a git shim that drops GIT_NO_LAZY_FETCH (what a git before 2.45 does with it): the protocol layer refuses it.
#   (C) a URL root reaches `git clone` with NO download policy of ours (a shim stands in: no network): the caller's GIT_ALLOW_PROTOCOL (set,
#       empty or unset) is left as it was, and the user's protocol.http.allow=never is honoured. (H1) --run-trace's command never inherits
#       the policy, so a test command that clones works, and a caller's own GIT_ALLOW_PROTOCOL reaches it.
#   (N) a walk over a rename still answers on the blobless clone, every commit read, no history_unread.
#   (N2) --pr-context names the changed files with no blob to diff; (N3) --quality-delta=REF refuses, names the partial clone and the way out.
#   (H2) --stray-content on the blobless clone: an unmerged branch whose blobs are absent is unknown, never merged (the full clone says unmerged).
#   (H3) --pr-context=REF on a DIRTY blobless tree lists the files; a diff git cannot read at all is a refusal naming the cause, not files="0".
#   (B) a long fixture (fast-import) under RIPWIRE_GIT_WALK_COMMITS: --for carries history_unread and the count; a warm second run still
#       does (the cut is cached; --no-cache walks again); --cochange carries history_cut on stdout and stderr; --json stays parseable, the cut on stderr only;
#       a budget above the history is silent, and byte-identical to no budget at all; (B8) --pack-task/--from-trace --metrics roots stay
#       well-formed under a cut, every spliced attribute on the root (ROOT-SPLICE-SIZE-1).
#   (T) a git shim that prints the first commits of the real walk and then goes silent for longer than the budget: --for, --cochange exit inside the
#       time budget's reach, disclosed; a shim silent from the first byte ends the same way.
#   (D) THE CLOCK CUT DECIDES NO VALUE (PR #813): a shim that hands the walk exactly EMIT_N records and then stalls, run at 0, 40 and 90
#       records — five verbs must answer byte for byte the same on stdout AND stderr, no commit count in the prose, churn= absent
#       (with its positive twin: an uncut walk prints churn=), a COMMIT cut still served as a floor, and the published determinism
#       claim unqualified again.
#   (M) --mcp: no comment line on the protocol stream, the cut in the answer's envelope; a stalled walk's short prefix is not stored; the cut
#       sentence and --help=all say the prefix moves with load; a zero-commit cut names the budget (M4); --exemplar starts no walk (L2).
#   (Q) a dirty partial clone's plain --quality-delta: history the churn kind could not read is unread_history= and exit 6, a failed
#       blame is churn="unknown" (never ambient), a cut window walk too; --quality-baseline refuses; a sidecar floor names renames.
#   (S) --slice --since on a partial clone: a refused blob or rename record is unread_at_rev, never file_absent_at_rev.
#   (R) red, only when RIPWIRE_BASE_BIN names a pre-fix binary: (P) fetches, (T) outlives its timeout, and (D) diverges.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$(mktemp -d "${TMPDIR:-/tmp}/rw-histwalk.XXXXXX")"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
ok()  { pass=$((pass+1)); echo "ok   $1"; }
bad() { fail=$((fail+1)); echo "FAIL $1"; }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
REALGIT="$(command -v git)"
echo "BIN=$BIN $( "$BIN" --version 2>/dev/null | head -1 )"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com GIT_CONFIG_NOSYSTEM=1 HOME="$TMP/home"
mkdir -p "$HOME"

# ── the promisor: enough history that a blobless clone misses blobs; a rename with an edit so similarity must read content ──
SRC="$TMP/src"; git init -q -b main "$SRC"
for i in 1 2 3 4 5 6; do
  printf 'int f%s( int a ) { return a + %s; }\nint g%s( int a ) { return f%s( a ) * 2; }\n' "$i" "$i" "$i" "$i" > "$SRC/m$i.c"
done
seq 1 200 > "$SRC/big.txt"
git -C "$SRC" add -A; git -C "$SRC" commit -qm one
for i in 1 2 3 4 5 6; do echo "// edit $i" >> "$SRC/m$i.c"; git -C "$SRC" add -A; git -C "$SRC" commit -qm "edit $i"; done
git -C "$SRC" mv big.txt moved.txt; echo tail >> "$SRC/moved.txt"; git -C "$SRC" add -A; git -C "$SRC" commit -qm rename
git -C "$SRC" checkout -qb side HEAD~2; echo side >> "$SRC/m1.c"; git -C "$SRC" add -A; git -C "$SRC" commit -qm side
git -C "$SRC" checkout -q main; git -C "$SRC" merge -q --no-edit side
git -C "$SRC" checkout -qb stray main; printf 'int stray_only( int a ) { return a * 7; }\n' > "$SRC/stray.c"; git -C "$SRC" add -A; git -C "$SRC" commit -qm stray
git -C "$SRC" checkout -q main
BARE="$TMP/remote.git"; git clone -q --bare "$SRC" "$BARE"; git -C "$BARE" config uploadpack.allowFilter true; git -C "$BARE" config uploadpack.allowAnySHA1InWant true
fresh_partial() {  # a brand-new blobless clone, so one verb's run cannot hide another's fetch
  rm -rf "$1"; git clone -q --filter=blob:none "file://$BARE" "$1" || exit 2
}
objs() { git -C "$1" count-objects -v | awk '/^(count|in-pack):/{n+=$2} END{print n}'; }
packs() { ls "$1/.git/objects/pack" 2>/dev/null | grep -c '\.pack$'; }

CL="$TMP/cl"; fresh_partial "$CL"
before="$(objs "$CL")"
missing="$(git -C "$CL" rev-list --objects --all --missing=print 2>/dev/null | grep -c '^?')"
[ "$missing" -gt 0 ] || { echo "SKIP: the clone is missing no blob; the fixture is not live"; exit 2; }
git -C "$CL" log -c --name-only --format=%H >/dev/null 2>&1
[ "$(objs "$CL")" -gt "$before" ] || { echo "SKIP: plain git did not fetch; the fixture is not live"; exit 2; }
ok "(P0) the fixture is live: plain git log fetched from the promisor"

VERBS=( "--for=edit f1" --metrics "--exemplar=f1" --cochange=m1.c --hotspots --owners=f1 --situ --quality-delta --rank-by=churn )
run_verbs() {  # label prefix, binary, extra env assignment
  local label="$1" bin="$2"; shift 2
  local v
  for v in "${VERBS[@]}"; do
    fresh_partial "$CL"
    local b p
    b="$(objs "$CL")"; p="$(packs "$CL")"
    ( cd "$CL" && env "$@" perl -e 'alarm 120; exec @ARGV' "$bin" "$CL" --no-cache "$v" >"$TMP/out" 2>"$TMP/err" ); local rc=$?
    if [ "$(objs "$CL")" = "$b" ] && [ "$(packs "$CL")" = "$p" ]; then echo "same"; else echo "fetched"; fi >"$TMP/verdict"
    echo "$v rc=$rc $(cat "$TMP/verdict")" >>"$TMP/verdicts.$label"
  done
}
: > "$TMP/verdicts.head"; run_verbs head "$BIN" X=1
while read -r line; do
  case "$line" in *" rc=0 same") ok "(P) no fetch, answered: $line" ;; *) bad "(P) $line" ;; esac
done < "$TMP/verdicts.head"

# ── (O) an old git: the shim drops the first layer ──
SHIMO="$TMP/shim-old"; mkdir -p "$SHIMO"
printf '#!/bin/sh\nunset GIT_NO_LAZY_FETCH\nexec "%s" "$@"\n' "$REALGIT" > "$SHIMO/git"; chmod +x "$SHIMO/git"
: > "$TMP/verdicts.old"; run_verbs old "$BIN" "PATH=$SHIMO:$PATH"
while read -r line; do
  case "$line" in *" rc=0 same") ok "(O) old git, no fetch, answered: $line" ;; *) bad "(O) $line" ;; esac
done < "$TMP/verdicts.old"

# ── (C) a URL root still clones ──
SHIMC="$TMP/shim-clone"; mkdir -p "$SHIMC"
cat > "$SHIMC/git" <<SH
#!/bin/sh
case " \$* " in *" clone "*) printf '[%s]\n' "\${GIT_ALLOW_PROTOCOL-unset}" >>"$TMP/clone-allow"; exit 1 ;; esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIMC/git"
cloneenv() { : > "$TMP/clone-allow"; ( cd "$TMP" && env "$@" PATH="$SHIMC:$PATH" TMPDIR="$TMP" "$BIN" "https://example.invalid/r.git" --refetch --no-cache >/dev/null 2>&1 ); }
cloneenv X=1
check "(C1) a URL root's clone carries no download policy of ours: the caller's allow-list is unset, not widened" 'grep -q "^\[unset\]$" "$TMP/clone-allow"'
cloneenv GIT_ALLOW_PROTOCOL=ssh
check "(C2) ... and the caller's own allow-list stays the caller's" 'grep -q "^\[ssh\]$" "$TMP/clone-allow"'
cloneenv GIT_ALLOW_PROTOCOL=
check "(C3) ... an EMPTY allow-list (nothing allowed) stays empty, it is not read as unset" 'grep -q "^\[\]$" "$TMP/clone-allow"'
printf '[protocol "http"]\n\tallow = never\n' > "$HOME/.gitconfig"
( cd "$TMP" && TMPDIR="$TMP" "$BIN" "http://127.0.0.1:9/x.git" --refetch --no-cache >"$TMP/out" 2>"$TMP/err" )
check "(C4) the user's protocol.http.allow=never is honoured by the URL root's clone" 'grep -q "not allowed" "$TMP/err" && ! grep -qi "failed to connect\|couldn.t connect" "$TMP/err"'
rm -f "$HOME/.gitconfig"

# ── (H1) the user's own command never inherits the download policy of the git commands ripwire runs ──
RTC="$TMP/rt-clone"; rm -rf "$RTC" "$TMP/rt-env"
( cd "$SRC" && "$BIN" "$SRC" --no-cache --run-trace="git clone -q file://$BARE $RTC && echo CLONED; env | grep -c '^GIT_NO_LAZY_FETCH\|^GIT_ALLOW_PROTOCOL=ripwire' > $TMP/rt-env" >"$TMP/out" 2>"$TMP/err" )
check "(H1) --run-trace: a command that clones through git is not refused by our allow-list" '[ -d "$RTC/.git" ] && ! grep -q "not allowed" "$TMP/out" "$TMP/err"'
check "(H1b) ... and its environment holds none of our download variables" '[ "$(cat "$TMP/rt-env" 2>/dev/null)" = 0 ]'
rm -f "$TMP/rt-env"
( cd "$SRC" && GIT_ALLOW_PROTOCOL=file "$BIN" "$SRC" --no-cache --run-trace="printf '%s' \"\${GIT_ALLOW_PROTOCOL-unset}\" > $TMP/rt-env" >"$TMP/out" 2>"$TMP/err" )
check "(H1c) ... a caller's own GIT_ALLOW_PROTOCOL reaches it unchanged" '[ "$(cat "$TMP/rt-env" 2>/dev/null)" = file ]'

# ── (N) the walk reads every commit of the blobless clone, rename included ──
fresh_partial "$CL"
( cd "$CL" && "$BIN" "$CL" --no-cache --for="edit f1" >"$TMP/out" 2>"$TMP/err" )
check "(N) --for on the blobless clone: the walk was read, no history_unread" '! grep -q history_unread "$TMP/out" && grep -q "churn=" "$TMP/out"'

git -C "$CL" log -1 >/dev/null
( cd "$CL" && "$BIN" "$CL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" )
check "(N2) --pr-context on a base whose blobs are absent still lists the changed files" 'grep -q "moved.txt\|m1.c" "$TMP/out"'
( cd "$CL" && "$BIN" "$CL" --no-cache --quality-delta=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(N3) --quality-delta=REF that needs absent blobs refuses and says why (rc=$rc)" '[ "$rc" != 0 ] && grep -q "partial clone" "$TMP/err"'
check "(N3b) ... and names the way out: a git archive of that sha in the user's own shell" 'grep -q "git archive [0-9a-f]* >/dev/null" "$TMP/err"'

# (H2) --stray-content: a branch whose blob this clone does not hold is unknown, never merged
fresh_partial "$CL"; git -C "$CL" branch stray origin/stray
( cd "$CL" && "$BIN" "$CL" --no-cache --stray-content >"$TMP/out" 2>"$TMP/err" )
check "(H2) --stray-content on a blobless clone: the unmerged branch is not reported merged" '! grep -q " merged=\"1\"" "$TMP/out" && grep -q "unknown=\"1\"" "$TMP/out"'
FULL="$TMP/full"; rm -rf "$FULL"; git clone -q "file://$BARE" "$FULL"; git -C "$FULL" branch stray origin/stray
( cd "$FULL" && "$BIN" "$FULL" --no-cache --stray-content >"$TMP/out" 2>"$TMP/err" )
check "(H2b) control: the full clone says the branch is unmerged" 'grep -q "unmerged=\"1\"" "$TMP/out"'

# (H3) --pr-context=REF on a DIRTY tree of a blobless clone lists the files (N2 is the clean tree)
fresh_partial "$CL"; echo "// dirty" >> "$CL/m1.c"
( cd "$CL" && "$BIN" "$CL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(H3) --pr-context=REF, dirty blobless tree: the changed files are listed, not files=\"0\" (rc=$rc)" '[ "$rc" = 0 ] && ! grep -q "<pr-context [^>]*files=\"0\"" "$TMP/out" && grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out" && grep -q "m1.c" "$TMP/out"'
SHIMD="$TMP/shim-nodiff"; mkdir -p "$SHIMD"
printf '#!/bin/sh\ncase " $* " in *" diff "*) exit 128 ;; esac\nexec "%s" "$@"\n' "$REALGIT" > "$SHIMD/git"; chmod +x "$SHIMD/git"
( cd "$CL" && PATH="$SHIMD:$PATH" "$BIN" "$CL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(H3b) a diff git cannot read at all is a refusal naming the cause, not an empty bundle (rc=$rc)" '[ "$rc" = 1 ] && grep -q "could not read the diff" "$TMP/err" && ! grep -q "<pr-context [^>]*files=\"0\"" "$TMP/out"'

# ── (F1) a partial clone starts no git that reads a blob: on a big one git parses every object of the promisor pack before it fails ──
# A logging shim records every git ripwire starts. A promisor repo must see no `--numstat`, no `-p` and no `archive` from the verbs that used
# them (--pr-context=REF, --quality-delta=REF, --whereis --with-history, --naming-calibration); the control is the full clone, which does start them.
# The fixtures hold a few dozen objects, where git fails at once, so only the shim can see what a ClickHouse-sized pack would turn into minutes.
SHIML="$TMP/shim-log"; mkdir -p "$SHIML"
cat > "$SHIML/git" <<SH
#!/bin/sh
printf '%s\\n' "\$*" >> "\$F1LOG"
case " \$* " in *" --numstat "*) [ -n "\${NUMSTAT_SLEEP:-}" ] && sleep "\$NUMSTAT_SLEEP"
                                  [ -n "\${NUMSTAT_FAIL:-}" ] && { printf '1\\t1\\tphantom_row.c\\n'; exit 3; } ;; esac
case " \$* " in *" diff "*" --name-only "*) [ -n "\${NAMEONLY_SLEEP:-}" ] && sleep "\$NAMEONLY_SLEEP" ;; esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIML/git"
blobreaders() { grep -c -e ' --numstat ' -e ' -p -U0' -e ' archive ' "$F1LOG" 2>/dev/null || true; }
fresh_partial "$CL"; git -C "$CL" log -1 >/dev/null
for v in --pr-context=HEAD~3 --quality-delta=HEAD~3 "--whereis=f1 --with-history" --naming-calibration; do
  export F1LOG="$TMP/f1log"; : > "$F1LOG"
  ( cd "$CL" && PATH="$SHIML:$PATH" perl -e 'alarm 60; exec @ARGV' "$BIN" "$CL" --no-cache $v >"$TMP/out" 2>"$TMP/err" )
  check "(F1) partial clone, $v: no git that reads a blob was started ($(blobreaders) of them)" '[ "$(blobreaders)" = 0 ]'
done
export F1LOG="$TMP/f1log"; : > "$F1LOG"
( cd "$CL" && PATH="$SHIML:$PATH" "$BIN" "$CL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" )
check "(F1b) ... --pr-context=REF on it still lists the changed files, and says it is a partial clone" 'grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out" && grep -q "partial clone" "$TMP/err"'
( cd "$CL" && PATH="$SHIML:$PATH" "$BIN" "$CL" --no-cache --whereis=f1 --with-history >"$TMP/out" 2>"$TMP/err" )
check "(F1c) ... the history probe says why it did not run: probed=\"0\" r=\"partial-clone\"" 'grep -q "probed=\"0\" r=\"partial-clone\"" "$TMP/out"'
( cd "$CL" && PATH="$SHIML:$PATH" "$BIN" "$CL" --no-cache --quality-delta=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(F1d) ... --quality-delta=REF with absent blobs still refuses, naming the partial clone (rc=$rc)" '[ "$rc" != 0 ] && grep -q "partial clone" "$TMP/err"'
: > "$F1LOG"; ( cd "$FULL" && PATH="$SHIML:$PATH" "$BIN" "$FULL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" )
check "(F1e) control: the full clone does run git diff --numstat ($(blobreaders) blob-reading gits)" '[ "$(blobreaders)" -gt 0 ]'
# the stalled case: a git that sits in --numstat for 90 s, budget 3 s (a loaded machine needs the headroom: an ingest alone can take 20 s, and the fallback is two more gits). Today: two serial numstats, wall 39 s, rc 0, no cut said.
# The budget these two arms set is the READ one (gitmine.h THE READ BUDGET): the diff reads stopped sharing the walk's clock, so the walk variable no longer moves them. test/gitreaddeadlinecheck.sh owns that split; here they only have to be CUT.
: > "$F1LOG"; t0=$(date +%s)
( cd "$FULL" && PATH="$SHIML:$PATH" NUMSTAT_SLEEP=90 RIPWIRE_GIT_READ_SECONDS=3 perl -e 'alarm 100; exec @ARGV' "$BIN" "$FULL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
secs=$(( $(date +%s) - t0 ))
check "(F1f) a git stalled in --numstat ends at the budget, not after it (rc=$rc ${secs}s), is said, and the files are listed" '[ "$rc" = 0 ] && [ "$secs" -lt 60 ] && grep -q "did not finish within the 3 s git budget" "$TMP/err" && grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out"'

# (F1g) CodeRabbit on #498, prcontext.h:235: the fallback list is read under the budget too. A git stalled in --numstat AND in --name-only (the
# promisor-pack scan of a big clone stalls both) ended after the fallback had run its whole stall. Now: one budget each, a refusal that says why.
: > "$F1LOG"; t0=$(date +%s)
( cd "$FULL" && PATH="$SHIML:$PATH" NUMSTAT_SLEEP=90 NAMEONLY_SLEEP=90 RIPWIRE_GIT_READ_SECONDS=3 perl -e 'alarm 100; exec @ARGV' "$BIN" "$FULL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
secs=$(( $(date +%s) - t0 ))
check "(F1g) a git stalled in --numstat and in --name-only ends within both budgets (rc=$rc ${secs}s), says so, and serves no list" ' [ "$secs" -lt 60 ] && grep -q "git diff --name-only did not finish within the 3 s git budget" "$TMP/err" && ! grep -q "files=\"[1-9]" "$TMP/out"'
# (F1h) CodeRabbit on #498, prcontext.h:286: a numstat that printed a row and then failed is a prefix, not a list; the tree-level list stands in
: > "$F1LOG"
( cd "$FULL" && PATH="$SHIML:$PATH" NUMSTAT_FAIL=1 "$BIN" "$FULL" --no-cache --pr-context=HEAD~3 >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(F1h) a git diff --numstat that fails after a row keeps no row: the list is the tree-level one (rc=$rc)" '[ "$rc" = 0 ] && ! grep -q phantom_row "$TMP/out" && grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out"'

# ── (B) the commit budget, on a long history ──
LONG="$TMP/long"; git init -q -b main "$LONG"
python3 -I - "$LONG" <<'PY' | git -C "$LONG" fast-import --quiet
import sys,time
now=int(time.time())
N=3000
out=sys.stdout
for i in range(N):
    body=f"int f{i%7}( int a ) {{ return a + {i}; }}\nint caller{i%7}( int a ) {{ return f{i%7}( a ); }}\n"
    out.write(f"commit refs/heads/main\nmark :{i+1}\ncommitter t <t@example.com> {now-(N-i)*600} +0000\ndata 1\nc\n")
    if i: out.write(f"from :{i}\n")
    out.write(f"M 100644 inline m{i%7}.c\ndata {len(body)}\n{body}\n")
PY
git -C "$LONG" reset -q --hard main
rw() { ( cd "$LONG" && "$BIN" "$LONG" "$@" ); }
C="$TMP/cache"; mkdir -p "$C"
RIPWIRE_GIT_WALK_COMMITS=100 rw --cache="$C/c" --for="caller f1" >"$TMP/out" 2>"$TMP/err"
check "(B1) --for: a commit cut is history_unread with the count" 'grep -q "history_unread=\"1\"" "$TMP/out" && grep -q "hit its budget after the newest 100 commits" "$TMP/out"'
RIPWIRE_GIT_WALK_COMMITS=100 rw --cache="$C/c" --for="caller f1" >"$TMP/out2" 2>/dev/null
check "(B2) warm: the cached prefix still says it is one" 'grep -q "hit its budget after the newest 100 commits" "$TMP/out2"'
RIPWIRE_GIT_WALK_COMMITS=100 rw --no-cache --cochange=m1.c >"$TMP/out" 2>"$TMP/err"
check "(B3) --cochange: history_cut on stdout and stderr" 'grep -q "<!--history_cut=1" "$TMP/out" && grep -q "history_cut=1" "$TMP/err"'
RIPWIRE_GIT_WALK_COMMITS=100 rw --no-cache --rank-by=churn --json >"$TMP/out" 2>"$TMP/err"
check "(B4) --json stays parseable: the cut on stderr only" '! grep -q "history_cut" "$TMP/out" && grep -q "history_cut" "$TMP/err" && python3 -I -c "import json,sys; json.load(open(sys.argv[1]))" "$TMP/out"'
RIPWIRE_GIT_WALK_COMMITS=3000 rw --no-cache --for="caller f1" 2>/dev/null | sed 's/ at="[^"]*"//; s/est_tokens="[^"]*"//' >"$TMP/at"
RIPWIRE_GIT_WALK_COMMITS=0 RIPWIRE_GIT_WALK_SECONDS=0 rw --no-cache --for="caller f1" 2>/dev/null | sed 's/ at="[^"]*"//; s/est_tokens="[^"]*"//' >"$TMP/none"
check "(B5) a budget exactly the history's size is silent, and byte-identical to no budget" '! grep -q "history_" "$TMP/at" && cmp -s "$TMP/at" "$TMP/none"'
RIPWIRE_GIT_WALK_COMMITS=abc RIPWIRE_GIT_WALK_SECONDS=-1 rw --no-cache --for="caller f1" 2>/dev/null | sed 's/ at="[^"]*"//; s/est_tokens="[^"]*"//' >"$TMP/badenv"
check "(B6) a malformed budget keeps the default" 'cmp -s "$TMP/badenv" "$TMP/none"'
# (B7) CodeRabbit on #498, gitmine.h:823: a budget past the ceiling keeps the default. UINT64_MAX wrapped the commit cap to `git log -n 0`
# (an empty history read as a clean one) and a huge SECONDS overflowed the deadline.
for big in 18446744073709551615 1000000001 99999999999999999999; do
  RIPWIRE_GIT_WALK_COMMITS=$big RIPWIRE_GIT_WALK_SECONDS=$big rw --no-cache --for="caller f1" 2>/dev/null | sed 's/ at="[^"]*"//; s/est_tokens="[^"]*"//' >"$TMP/bigenv"
  check "(B7) a budget of $big keeps the default: the answer is byte-identical to no budget" 'cmp -s "$TMP/bigenv" "$TMP/none"'
done
RIPWIRE_GIT_WALK_COMMITS=18446744073709551615 rw --no-cache --cochange=m1.c >"$TMP/out" 2>"$TMP/err"
check "(B7b) ... and --cochange under COMMITS=UINT64_MAX reads the history (commits found), not an empty one" 'grep -q "<cochange [^>]*commits=\"[1-9]" "$TMP/out"'
# (B8) ROOT-SPLICE-SIZE-1: --pack-task --metrics and --from-trace --metrics run the walk too, and their roots take attributes after
# ctxRootOpen built them (packtask.h appendPackTaskRootExtras; tracelocus.h notes_degraded= and next=). A cut walk's definition
# comment follows the root's '>', so a splice at size()-1 landed inside it (`.-- notes_degraded="1">`, ill-formed). A degraded
# .ripwire_notes makes both owe notes_degraded=; the trace frame makes --from-trace owe next=. Each document must parse and carry
# every one ON its root (counted: an absent attribute fails, so a run that splices nothing cannot pass).
printf 'm1.c::f1\t2026-01-01\tkept note\nthis line has no tabs at all\n' > "$LONG/.ripwire_notes"
printf '==1==ERROR: AddressSanitizer: heap-use-after-free\n    #0 0x1 in f1 %s/m1.c:1\n    #1 0x2 in caller1 %s/m1.c:2\n' "$LONG" "$LONG" > "$TMP/trace.txt"
rootattrs() { python3 -I - "$TMP/out" "$@" <<'PY2'
import sys, xml.etree.ElementTree as ET
try:
    root = ET.parse(sys.argv[1]).getroot()
except ET.ParseError as e:
    print("     does not parse:", e); sys.exit(1)
miss = [a for a in sys.argv[2:] if a not in root.attrib]
print("     root <%s>: %d of %d attribute(s) present%s" % (root.tag, len(sys.argv) - 2 - len(miss), len(sys.argv) - 2, (" missing " + " ".join(miss)) if miss else ""))
sys.exit(1 if miss else 0)
PY2
}
RIPWIRE_GIT_WALK_COMMITS=100 rw --no-cache --pack-task="caller f1" --metrics >"$TMP/out" 2>/dev/null; rc=$?
check "(B8a) --pack-task --metrics under a cut walk: well-formed, history_unread= and notes_degraded= on the root (rc=$rc)" '[ "$rc" = 0 ] && rootattrs history_unread notes_degraded'
RIPWIRE_GIT_WALK_COMMITS=100 rw --no-cache --from-trace="$TMP/trace.txt" --metrics >"$TMP/out" 2>/dev/null; rc=$?
check "(B8b) --from-trace --metrics under a cut walk: well-formed, history_unread=, notes_degraded= and next= on the root (rc=$rc)" '[ "$rc" = 0 ] && rootattrs history_unread notes_degraded next'
rm -f "$LONG/.ripwire_notes"

# ── (T) the time budget against a git that stops talking ──
SHIMT="$TMP/shim-stall"; mkdir -p "$SHIMT"
cat > "$SHIMT/git" <<SH
#!/bin/sh
# Only the record walk stalls: it prints what real git prints for the first commits, then says nothing for far longer than the budget.
case " \$* " in
  *" -z "*" --raw "*|*" -z --raw "*)
    if [ -n "\${STALL_AT_START:-}" ]; then
      # STALL_ONCE=<file>: only the first walk stalls (an earlier request's cut, then a request the budget never touched)
      if [ -z "\${STALL_ONCE:-}" ] || [ ! -e "\$STALL_ONCE" ]; then [ -z "\${STALL_ONCE:-}" ] || : > "\$STALL_ONCE"; exec sleep 45; fi
    fi
    "$REALGIT" "\$@" -n 5 2>/dev/null | cat; exec sleep 45 ;;
esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIMT/git"
timed() { local t0 rc; t0=$(date +%s); ( cd "$LONG" && PATH="$SHIMT:$PATH" RIPWIRE_GIT_WALK_SECONDS="${TWS:-2}" perl -e 'alarm 30; exec @ARGV' "$1" "$LONG" --no-cache "${@:2}" >"$TMP/out" 2>"$TMP/err" ); rc=$?; echo "$rc $(( $(date +%s) - t0 ))"; }
read -r rc secs <<<"$(timed "$BIN" --for="caller f1")"
check "(T1) --for against a git gone silent: exit 0, on time (rc=$rc ${secs}s), disclosed" '[ "$rc" = 0 ] && [ "$secs" -lt 25 ] && grep -q "history_unread=\"1\"" "$TMP/out"'
read -r rc secs <<<"$(timed "$BIN" --cochange=m1.c)"
check "(T2) --cochange against a git gone silent: on time (rc=$rc ${secs}s), disclosed" '[ "$secs" -lt 25 ] && grep -q "history_cut=1" "$TMP/err"'
export STALL_AT_START=1 TWS=3   # a budget of its own: T1's prefix is cached under its budget
read -r rc secs <<<"$(timed "$BIN" --for="caller f1")"
check "(T3) --for against a git silent from the first byte: exit 0, on time (rc=$rc ${secs}s), disclosed" '[ "$rc" = 0 ] && [ "$secs" -lt 25 ] && grep -q "history_unread=\"1\"" "$TMP/out" && grep -q "ran out of its wall.clock budget" "$TMP/out"'
unset STALL_AT_START

# ── (D) THE CLOCK CUT DECIDES NO VALUE (PR #813: windows-package ran the exe twice and the two runs disagreed on where the walk
# was cut — "the newest 9756 commits" against "the newest 9770" — so churn= and amp= were absent from one run's rows and present
# in the other). How far a walk gets before the wall clock stops it moves with machine load, so no emitted byte may depend on it:
# a clock-cut walk's commits are not counted at all, and the answer is the same whether the walk read 0 commits or 89.
# The divergence is forced DETERMINISTICALLY here — a shim that hands the walk exactly EMIT_N real records and then goes silent
# past the budget — so a run under no load reproduces what a loaded Windows runner hit. Three EMIT_N values, one expected answer.
SHIMD="$TMP/shim-emitn"; mkdir -p "$SHIMD"
cat > "$SHIMD/git" <<SH
#!/bin/sh
# EMIT_N real records, then silence for far longer than the budget: the walk is clock-cut after exactly EMIT_N-1 visited commits.
case " \$* " in
  *" -z "*" --raw "*|*" -z --raw "*)
    echo "\$EMIT_N" >>"$TMP/emitlog"
    "$REALGIT" "\$@" -n "\$EMIT_N" 2>/dev/null | cat
    exec sleep 45 ;;
esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIMD/git"
# $1 = EMIT_N, $2 = output basename, rest = verb flags. stdout and stderr are both captured: the cut sentence rides stderr.
demit() { local n="$1" tag="$2"; shift 2
  ( cd "$LONG" && PATH="$SHIMD:$PATH" EMIT_N="$n" RIPWIRE_GIT_WALK_SECONDS=2 perl -e 'alarm 40; exec @ARGV' "$BIN" "$LONG" --no-cache "$@" \
      >"$TMP/d.$tag.out" 2>"$TMP/d.$tag.err" ); echo $?
}
dpair() {  # $1 = arm id, $2 = label, rest = verb flags. Three prefixes (0, 40, 90 records) must give ONE answer, on stdout and stderr.
  local id="$1" label="$2"; shift 2
  : > "$TMP/emitlog"
  local r0 r40 r90; r0="$( demit 0 "${id}a" "$@" )"; r40="$( demit 40 "${id}b" "$@" )"; r90="$( demit 90 "${id}c" "$@" )"
  # NOT VACUOUS: the shim must really have fed three different prefixes, and the budget must really have fired in all three
  # (a run the clock never cut, or a shim that emitted the same prefix thrice, cannot pass this as "identical").
  check "($id) $label: the shim fed 0/40/90 records and all three runs were clock-cut" \
        '[ "$(tr "\n" " " < "$TMP/emitlog")" = "0 40 90 " ] && grep -lq "history_cut\|history_unread" "$TMP/d.'"$id"'a.out" "$TMP/d.'"$id"'a.err"'
  check "($id) $label: the three runs agree byte for byte on stdout (rc $r0/$r40/$r90)" \
        'cmp -s "$TMP/d.'"$id"'a.out" "$TMP/d.'"$id"'b.out" && cmp -s "$TMP/d.'"$id"'b.out" "$TMP/d.'"$id"'c.out"'
  check "($id) $label: ... and on stderr, and the three exit codes match" \
        'cmp -s "$TMP/d.'"$id"'a.err" "$TMP/d.'"$id"'b.err" && cmp -s "$TMP/d.'"$id"'b.err" "$TMP/d.'"$id"'c.err" && [ "'"$r0"'" = "'"$r40"'" ] && [ "'"$r40"'" = "'"$r90"'" ]'
}
dpair D1 "--for"             --for="caller f1"
dpair D2 "--cochange"        --cochange=m1.c
dpair D3 "--hotspots"        --hotspots
dpair D4 "--rank-by=churn"   --rank-by=churn
dpair D5 "--owners"          --owners
# (D6) and no load-dependent NUMBER survives in the prose either: a clock cut names no commit count, and says what it did instead.
# The prose itself spells `churn=` ("churn= is absent"), so a churn COUNT is matched, never the bare name.
check "(D6) a clock cut's disclosure carries no commit count, and says the commits are not counted" \
      '! grep -q "after the newest" "$TMP/d.D1c.out" && grep -q "none of its commits is counted" "$TMP/d.D1c.out" && grep -q "RIPWIRE_GIT_WALK_COMMITS" "$TMP/d.D1c.out"'
check "(D6b) ... and churn= carries no count on any row" '! grep -qE "churn=\"?[0-9]" "$TMP/d.D1c.out"'
# (D7) THE POSITIVE TWIN, so (D6b) cannot pass because the fixture has no churn: the same verb with the budget off prints churn=.
( cd "$LONG" && RIPWIRE_GIT_WALK_SECONDS=0 RIPWIRE_GIT_WALK_COMMITS=0 "$BIN" "$LONG" --no-cache --for="caller f1" >"$TMP/d.full.out" 2>/dev/null )
check "(D7) the fixture does have churn to lose: an uncut walk prints a churn count and no history_unread" \
      'grep -qE "churn=\"?[0-9]" "$TMP/d.full.out" && ! grep -q "history_unread" "$TMP/d.full.out"'
# (D8) THE OTHER TWIN: a COMMIT cut is reproducible by construction, so it is still SERVED as a floor — the fix must not have
# bought determinism by dropping the budget's answer altogether.
for i in 1 2; do ( cd "$LONG" && RIPWIRE_GIT_WALK_COMMITS=100 "$BIN" "$LONG" --no-cache --for="caller f1" >"$TMP/d.cc$i.out" 2>/dev/null ); done
check "(D8) a commit cut is still served as a floor, with its count, and the two runs agree" \
      'cmp -s "$TMP/d.cc1.out" "$TMP/d.cc2.out" && grep -q "hit its budget after the newest 100 commits" "$TMP/d.cc1.out" && grep -qE "churn=\"?[0-9]" "$TMP/d.cc1.out"'
# (D9) the determinism CLAIM is unqualified again — the exception the clock cut forced into --help, the README and the reference
# guide is gone. Both halves are checked: a "must not say X" alone passes on text that says nothing at all.
"$BIN" --help=all 2>/dev/null >"$TMP/d.help"
check "(D9) --help=all claims byte-identical runs with no history-cut exception" \
      'grep -q "determinism: output is byte-identical run-to-run  (" "$TMP/d.help" && ! grep -q "except a disclosed history cut" "$TMP/d.help"'
check "(D9b) the README and the reference guide carry no cut exception either" \
      'grep -q "byte-identical, and a warm run equals a cold one" "$ROOT/README.md" && ! grep -q "except a disclosed history cut" "$ROOT/README.md" "$ROOT/docs/REFERENCE_GUIDE.md" && grep -q "Two runs over one tree produce the same bytes," "$ROOT/docs/REFERENCE_GUIDE.md"'

# ── (M) a cut is said where the host can hold it ──
# (M1) --mcp: stdout is the protocol, so no comment line on it; the cut rides the envelope of the answer that read it.
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"cochange\",\"arguments\":{\"path\":\"$LONG\",\"file\":\"m1.c\"}}}" \
  | ( cd "$LONG" && RIPWIRE_GIT_WALK_COMMITS=100 perl -e 'alarm 60; exec @ARGV' "$BIN" "$LONG" --mcp >"$TMP/out" 2>"$TMP/err" )
check "(M1) --mcp: every stdout line is a JSON-RPC message (no history_cut comment line)" 'python3 -I -c "import json,sys; [json.loads(l) for l in open(sys.argv[1]) if l.strip()]" "$TMP/out" && ! grep -q "<!--" "$TMP/out"'
check "(M1b) ... and the answer that read a cut walk carries it in its envelope" 'grep -q "_history_cut" "$TMP/out" && grep -q "history_cut" "$TMP/err"'

# (M3) a counting shim: how many record walks ran. The stall variant also goes silent after 5 commits.
SHIMW="$TMP/shim-count"; mkdir -p "$SHIMW"
cat > "$SHIMW/git" <<SH
#!/bin/sh
case " \$* " in *" -z "*" --raw "*|*" -z --raw "*)
  echo walk >>"$TMP/walklog"
  if [ -n "\${STALL_AFTER_5:-}" ]; then "$REALGIT" "\$@" -n 5 2>/dev/null | cat; exec sleep 45; fi ;;
esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIMW/git"
walks() { [ -f "$TMP/walklog" ] && wc -l < "$TMP/walklog" | tr -d ' ' || echo 0; }
QC="$TMP/qc"; mkdir -p "$QC"; rm -f "$TMP/walklog"
wrun() { ( cd "$LONG" && PATH="$SHIMW:$PATH" TMPDIR="$QC" RIPWIRE_GIT_WALK_COMMITS=100 perl -e 'alarm 60; exec @ARGV' "$BIN" "$LONG" "$@" >"$TMP/out" 2>"$TMP/err" ); }
wrun --for="caller f1"; w1="$(walks)"
wrun --for="caller f1"; w2="$(walks)"
wrun --no-cache --for="caller f1"; w3="$(walks)"
check "(M3a) a stored commit cut is served warm (walks $w1 then $w2) ..." '[ "$w1" -ge 1 ] && [ "$w2" = "$w1" ]'
check "(M3b) ... and --no-cache walks again instead of serving it (walks $w3)" '[ "$w3" -gt "$w2" ] && grep -q "history_unread=\"1\"" "$TMP/out"'
# a stalled git's 5-commit prefix is not stored as the answer for that HEAD
rm -f "$TMP/walklog"; QC="$TMP/qc2"; mkdir -p "$QC"
STALL_AFTER_5=1 RIPWIRE_GIT_WALK_SECONDS=2 wrun --for="caller f1"; s1="$(walks)"
STALL_AFTER_5=1 RIPWIRE_GIT_WALK_SECONDS=2 wrun --for="caller f1"; s2="$(walks)"
check "(M3c) a short prefix of a stalled walk is not stored: the second run walks again (walks $s1 then $s2), disclosed" '[ "$s2" -gt "$s1" ] && grep -q "history_unread=\"1\"" "$TMP/out"'
check "(M3d) the cut disclosure says WHY the clock cut's commits are not counted (how far it gets moves with machine load)" 'grep -q "moves with machine load" "$TMP/out" && grep -q "none of its commits is counted" "$TMP/out"'
# (M3e) the stalled walk's answer stands on its own: it never reports a commit count the clock chose, and it names the budget
# that WOULD give a reproducible prefix. (D9) carries the published determinism claim.
check "(M3e) a stalled walk's answer names no clock-chosen commit count and points at the commit budget" '! grep -q "after the newest" "$TMP/out" && grep -q "RIPWIRE_GIT_WALK_COMMITS" "$TMP/out"'
# (M4) a walk cut before its first commit is not "git unavailable"
export STALL_AT_START=1 TWS=2
for v in --hotspots --owners "--cochange"; do
  read -r rc secs <<<"$(timed "$BIN" $v)"
  check "(M4) $v against a git silent from the first byte: exit 1, names the budget, not an unavailable git (rc=$rc)" '[ "$rc" = 1 ] && grep -q "hit its budget" "$TMP/err" && ! grep -q "git unavailable" "$TMP/err"'
done
unset STALL_AT_START TWS
# (M5) CodeRabbit on #498, verbs_report.h:1405: a --since window is not "empty" when the walk was cut before its first record
export STALL_AT_START=1 TWS=2
for v in --hotspots --cochange; do
  read -r rc secs <<<"$(timed "$BIN" $v --since="1 year ago")"
  check "(M5) $v --since=... against a git silent from the first byte: exit 1, names the budget, no empty-window claim (rc=$rc)" '[ "$rc" = 1 ] && grep -q "hit its budget" "$TMP/err" && ! grep -q "matched no commits" "$TMP/out"'
done
# (M5b) the neighbour the review did not name: --rank-by=churn --since says "found no commits in its window" of a walk that was only cut
read -r rc secs <<<"$(timed "$BIN" --rank-by=churn "--since=1 year ago")"
check "(M5b) --rank-by=churn --since=... against a git silent from the first byte: the no-commits line names the budget (rc=$rc)" 'grep -q "found no commits in its window (its git history walk hit its budget" "$TMP/err"'
unset STALL_AT_START TWS
# (F2) the same refusal over MCP: the error of `owners` (and `symbol`) names the budget, not "no git history"
export STALL_AT_START=1
for sym in "" f1; do
  printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"owners\",\"arguments\":{\"path\":\"$LONG\",\"symbol\":\"$sym\"}}}" \
    | ( cd "$LONG" && PATH="$SHIMT:$PATH" RIPWIRE_GIT_WALK_SECONDS=1 perl -e 'alarm 60; exec @ARGV' "$BIN" "$LONG" --mcp --no-cache >"$TMP/out" 2>"$TMP/err" )
  check "(F2) --mcp owners symbol='$sym' against a git silent from the first byte: the error names the budget, not a missing history" 'grep -q "hit its budget" "$TMP/out" && ! grep -q "no git history" "$TMP/out"'
done
unset STALL_AT_START
# (F2b) CodeRabbit on #498, mcp.h:2505: the cause is THIS request's. One server, two calls: the first walk is cut, the second request is a
# symbol that does not exist; its refusal is the missing symbol, not the first request's budget.
export STALL_AT_START=1
rm -f "$TMP/stalled"
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"owners\",\"arguments\":{\"path\":\"$LONG\",\"symbol\":\"\"}}}" \
  "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"owners\",\"arguments\":{\"path\":\"$LONG\",\"symbol\":\"zz_no_such_symbol\"}}}" \
  | ( cd "$LONG" && PATH="$SHIMT:$PATH" STALL_ONCE="$TMP/stalled" RIPWIRE_GIT_WALK_SECONDS=1 perl -e 'alarm 60; exec @ARGV' "$BIN" "$LONG" --mcp --no-cache >"$TMP/out" 2>"$TMP/err" )
check "(F2b) --mcp: the first owners call names the budget; a later call for a missing symbol does not" 'grep "\"id\":2" "$TMP/out" | grep -q "hit its budget" && ! grep "\"id\":3" "$TMP/out" | grep -q "hit its budget" && grep -q "\"id\":3" "$TMP/out"'
unset STALL_AT_START
# (L2) --exemplar runs no history walk (it prints neither churn= nor amp=)
rm -f "$TMP/walklog"; QC="$TMP/qc3"; mkdir -p "$QC"
wrun --no-cache --exemplar=f1
check "(L2) --exemplar starts no record walk (walks $(walks))" '[ "$(walks)" = 0 ] && [ -s "$TMP/out" ]'

# ── (Q) hwh-fix4 N1: plain --quality-delta on a DIRTY partial clone. short-horizon-churn's gating input is git history (the window
# commit counts, the window ref tree, the blame of the edited lines); a refused or failed read is unread_history= on the answer,
# churn="unknown" on the row, and exit 6 when no row gates — never gating="0" exit 0. The full clone is every arm's positive twin.
QSRC="$TMP/qsrc"; git init -q -b main "$QSRC"; mkdir "$QSRC/src"
qhot() { printf 'int hot(){\n    int x = %s;\n    return x%s;\n}\nint cold(){ return 1; }\nint drive(){ return hot()+cold(); }\n' "$1" "$2" > "$3/src/f.cpp"; }
qhot 1 "" "$QSRC"; git -C "$QSRC" add -A; git -C "$QSRC" commit -qm c1
qhot 2 "" "$QSRC"; git -C "$QSRC" add -A; git -C "$QSRC" commit -qm c2
qhot 2 " + 0" "$QSRC"; git -C "$QSRC" add -A; git -C "$QSRC" commit -qm c3
printf 'int lone(){ return 0; }\nint uselone(){ int v = lone(); return v; }\n' > "$QSRC/src/g.cpp"; git -C "$QSRC" add -A; git -C "$QSRC" commit -qm c4
QBARE="$TMP/qremote.git"; git clone -q --bare "$QSRC" "$QBARE"; git -C "$QBARE" config uploadpack.allowFilter true; git -C "$QBARE" config uploadpack.allowAnySHA1InWant true
qclone() {  # $1 dir, $2 full|part; dirty unless $3=clean
  rm -rf "$1"
  if [ "$2" = part ]; then git clone -q --filter=blob:none "file://$QBARE" "$1" || exit 2; else git clone -q "file://$QBARE" "$1" || exit 2; fi
  [ "${3:-dirty}" = clean ] || qhot 3 " + 1" "$1"
}
qd() {  # $1 dir, rest = flags; stdout $TMP/out, stderr $TMP/err, echoes rc
  ( cd "$1" && perl -e 'alarm 120; exec @ARGV' "$BIN" "$1" --cache="$TMP/qcache.$RANDOM" "${@:2}" >"$TMP/out" 2>"$TMP/err" ); echo $?
}
QF="$TMP/qfull"; QP="$TMP/qpart"
qclone "$QF" full; rc="$(qd "$QF" --quality-delta)"
check "(Q0) full clone, dirty: the churn row gates, exit 2 (rc=$rc)" '[ "$rc" = 2 ] && grep -q "churn=\"self\"[^>]*gating=\"1\"" "$TMP/out" && ! grep -q " unread_history=\"" "$TMP/out"'
qclone "$QP" part; rc="$(qd "$QP" --quality-delta)"
check "(Q1) partial clone, dirty, window tree refused: unread_history=\"churn-tree\", exit 6, never gating 0 exit 0 (rc=$rc)" '[ "$rc" = 6 ] && grep -q "gating=\"0\"[^>]*unread_history=\"churn-tree\"" "$TMP/out" && grep -q "not a clean pass" "$TMP/err"'
rc="$(qd "$QP" --quality-delta --json)"
check "(Q1j) the same over --json: \"unread_history\":[\"churn-tree\"], exit 6 (rc=$rc)" '[ "$rc" = 6 ] && python3 -I -c "import json,sys; d=json.load(open(sys.argv[1])); sys.exit(0 if d[\"unread_history\"]==[\"churn-tree\"] and d[\"gating\"]==0 else 1)" "$TMP/out"'
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"quality_delta\",\"arguments\":{\"path\":\"$QP\"}}}" \
  | ( cd "$QP" && perl -e 'alarm 120; exec @ARGV' "$BIN" "$QP" --mcp --cache="$TMP/qcache.mcp" >"$TMP/out" 2>"$TMP/err" ); rc=$?
check "(Q1m) the same over MCP quality_delta: the answer carries unread_history (rc=$rc)" '[ "$rc" = 0 ] && grep "\"id\":2" "$TMP/out" | grep -q "unread_history.*churn-tree"'
# (Q2) shape 2: the window ref tree's blobs fetched by hand, the intermediate blob still absent, so the blame of the edited lines fails
git -C "$QP" archive "$(git -C "$QP" rev-list --max-parents=0 HEAD)" >/dev/null 2>&1
rc="$(qd "$QP" --quality-delta)"
check "(Q2) partial clone, blame refused: the row says churn=\"unknown\" (not ambient), unread_history=\"churn-blame\", exit 6 (rc=$rc)" '[ "$rc" = 6 ] && grep -q "churn=\"unknown\"" "$TMP/out" && ! grep -q "churn=\"ambient\"" "$TMP/out" && grep -q "unread_history=\"churn-blame\"" "$TMP/out"'
# (Q3) neighbour: a walk cut before the window floor (commit budget 1) on the FULL clone: a rewritten symbol in a file under the bar
rc="$(RIPWIRE_GIT_WALK_COMMITS=1 qd "$QF" --quality-delta)"
check "(Q3) full clone, window walk cut: unread_history=\"churn-window\", exit 6, not a clean 0 (rc=$rc)" '[ "$rc" = 6 ] && grep -q "unread_history=\"churn-window\"" "$TMP/out"'
# (Q4) negative twins: a CLEAN partial clone reads nothing it needs, so no unread_history and exit 0; a dirty edit outside every
# churned file (g.cpp has one commit) needs no history either
qclone "$QP" part clean; rc="$(qd "$QP" --quality-delta)"
check "(Q4) partial clone, clean tree: no unread_history, exit 0 (rc=$rc)" '[ "$rc" = 0 ] && grep -q "<quality-delta" "$TMP/out" && ! grep -q " unread_history=\"" "$TMP/out"'
printf 'int lone(){ return 9; }\nint uselone(){ int v = lone(); return v; }\n' > "$QP/src/g.cpp"; rc="$(qd "$QP" --quality-delta)"
check "(Q4b) partial clone, an edit only to a file with one window commit: no unread_history, exit 0 (rc=$rc)" '[ "$rc" = 0 ] && grep -q "<quality-delta" "$TMP/out" && ! grep -q " unread_history=\"" "$TMP/out"'
# (Q5) --quality-baseline on the dirty partial clone: "absorbs nothing" is not established, so the pin refuses; --allow-dirty pins
qclone "$QP" part; rc="$(qd "$QP" --quality-baseline)"
check "(Q5) --quality-baseline, dirty partial clone: refuses naming the unread history, no sidecar written (rc=$rc)" '[ "$rc" = 1 ] && grep -q "could not tell whether" "$TMP/err" && [ ! -e "$QP/.ripwire_quality_baseline" ]'
rc="$(qd "$QP" --quality-baseline --allow-dirty)"
check "(Q5b) --allow-dirty pins anyway (rc=$rc)" '[ "$rc" = 0 ] && [ -e "$QP/.ripwire_quality_baseline" ]'
# (Q6) neighbour: a sidecar floor on a partial clone — the rename record that re-files baseline rows (read when the ack ledger is not
# empty: identity healing) was refused
qack() { printf 'ack complexity 1111111111111111 1 historywalkcheck-q6\n' > "$1/.ripwire_quality_acks"; }
qclone "$QP" part clean; qd "$QP" --quality-baseline >/dev/null; qack "$QP"; qhot 3 " + 1" "$QP"; rc="$(qd "$QP" --quality-delta)"
check "(Q6) sidecar floor on a partial clone: unread_history names renames, exit 6 (rc=$rc)" '[ "$rc" = 6 ] && grep -q "baseline=\"sidecar\"[^>]*unread_history=\"[a-z,-]*renames\"" "$TMP/out"'
qclone "$QF" full clean; qd "$QF" --quality-baseline >/dev/null; qack "$QF"; qhot 3 " + 1" "$QF"; rc="$(qd "$QF" --quality-delta)"
check "(Q6b) the same on the full clone: no unread_history (rc=$rc)" '[ "$rc" != 6 ] && grep -q "baseline=\"sidecar\"" "$TMP/out" && ! grep -q " unread_history=\"" "$TMP/out"'

# ── (S) hwh-fix4 N2: --slice --since on a partial clone. A refused read is unread_at_rev, never file_absent_at_rev ──
qclone "$QP" part clean; qclone "$QF" full clean
rc="$(qd "$QP" --no-cache --slice=hot:x --since=HEAD~2)"
check "(S1) partial clone, the path is in the REV tree, its blob absent: status=\"unread_at_rev\", not file_absent (rc=$rc)" '[ "$rc" = 0 ] && grep -q "status=\"unread_at_rev\" comparable=\"0\"" "$TMP/out"'
rc="$(qd "$QF" --no-cache --slice=hot:x --since=HEAD~2)"
check "(S1b) the same on the full clone: status=\"ok\" (rc=$rc)" '[ "$rc" = 0 ] && grep -q "status=\"ok\"" "$TMP/out"'
rc="$(qd "$QF" --no-cache --slice=uselone:v --since=HEAD~1)"
check "(S2) full clone, a file added after REV: still file_absent_at_rev (rc=$rc)" '[ "$rc" = 0 ] && grep -q "status=\"file_absent_at_rev\"" "$TMP/out"'
rc="$(qd "$QP" --no-cache --slice=uselone:v --since=HEAD~1)"
check "(S2b) partial clone, the same file: the rename record was not read, so absence is not claimed: unread_at_rev (rc=$rc)" '[ "$rc" = 0 ] && grep -q "status=\"unread_at_rev\"" "$TMP/out"'

# ── (R) red-first, on a named pre-fix binary ──
if [ -n "${RIPWIRE_BASE_BIN:-}" ]; then
  VERBS=( "--for=edit f1" --cochange=m1.c )
  : > "$TMP/verdicts.base"; run_verbs base "$RIPWIRE_BASE_BIN" X=1
  check "(R1) the pre-fix binary fetched on the partial clone" '[ "$(grep -c fetched "$TMP/verdicts.base")" -gt 0 ]'
  read -r rc secs <<<"$(timed "$RIPWIRE_BASE_BIN" --for="caller f1")"
  check "(R2) the pre-fix binary outlived a silent git (rc=$rc ${secs}s)" '[ "$rc" != 0 ] && [ "$secs" -ge 29 ]'
  # (R3) the (D) adversary: on a binary whose clock cut still decides a value, the 40-record and 90-record runs DIFFER. This is
  # what keeps (D) from passing vacuously — reintroduce a load-dependent value and this arm goes green while (D1) goes red.
  : > "$TMP/emitlog"
  DBIN="$BIN"; BIN="$RIPWIRE_BASE_BIN"; demit 40 R3b --for="caller f1" >/dev/null; demit 90 R3c --for="caller f1" >/dev/null; BIN="$DBIN"
  check "(R3) the pre-fix binary's clock cut decided a value: the 40-record and 90-record runs differ" \
        '! cmp -s "$TMP/d.R3b.out" "$TMP/d.R3c.out" && grep -q "after the newest 39 commits" "$TMP/d.R3b.out" && grep -q "after the newest 89 commits" "$TMP/d.R3c.out"'
fi

echo "historywalkcheck: $pass ok, $fail failed"
[ "$fail" = 0 ]
