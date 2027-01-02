#!/usr/bin/env bash
# cloneblockcheck.sh — NEARCLONE-BLOCK gate: a contiguous block copied (renamed) into a DIFFERENT, larger function is a
# type="block" clone (cloneblock.h findClonesBlock): --clones lists it, --quality-delta reports a duplication row with
# block_at=, and the row gates only when the run covers at least half the smaller body (kBlockGatePct).
#
#   (a) py: a 12-line renamed validation block embedded in a ~33-line function -> --clones type="block" pairs the two files,
#       qd duplication row with block_at=, gating="1", exit 2.
#   (b) ts: the same shape in TypeScript -> same as (a).
#   (c) minor: the block embedded in a function whose smaller partner is itself >2x the run -> block_at= row, not gating, exit 0.
#   (d) idiom: two test functions that are the same assertion table with different literals -> no block row (table filter).
#   (e) held at baseline: both copies already in the base, an unrelated edit -> no duplication row, exit 0.
#   (f) nested: the block in a nested def AND in its enclosing function -> block groups, but never outer paired with its own inner.
#   (g) determinism: (a) twice is byte-identical.
#   (h) new-new: both copies are NEW in the head (the base holds an unrelated file) -> block_at= rows, every one
#       origin="new-symbol" and none gating, exit 0 — the duplication origin rule (cloneGroupIsNew): a block row gates only
#       when a member existed at the baseline, so new code duplicating itself is printed, never gated. Zero rows seen FAILs.
#   (i) promoted (BLOCK-HELD, M2 kit 1209 item 6): the base holds a block PAIR of two functions; the head makes one a whole-body
#       copy of the other -> a whole-body duplication row (no block_at=), gating, exit 2. Its twin (i-ctl) is the same head over a
#       base with no shared block, which must answer the same row: the block pair at the baseline holds only a block row, never the
#       whole-body copy made later (before the fix, (i) exited 0 with no row while (i-ctl) gated).
# Each arm counts what it saw: zero block rows on a positive arm is a FAIL, not a pass.
#
# Usage: test/cloneblockcheck.sh [BIN]   (default build/ripwire). Red before the matcher: (a), (b), (c) fail. Red before
# BLOCK-HELD (src/quality.h Snapshot::blockGroups): (i) fails.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" cloneblockcheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "cloneblockcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

pyparse(){ cat <<'EOF'
def parse_config(record):
    if record is None:
        raise ValueError("record is required")
    name = record.get("name")
    if not name or not isinstance(name, str):
        raise ValueError("name must be a non-empty string")
    name = name.strip().lower()
    port = record.get("port", 8080)
    if not isinstance(port, int) or port < 1 or port > 65535:
        raise ValueError("port out of range")
    timeout = record.get("timeout", 30.0)
    if timeout <= 0:
        raise ValueError("timeout must be positive")
    tags = record.get("tags") or []
    cleaned = []
    for tag in tags:
        tag = str(tag).strip()
        if tag and tag not in cleaned:
            cleaned.append(tag)
    cfg = {"name": name, "port": port, "timeout": timeout, "tags": cleaned}
    return cfg
EOF
}
pyblock(){ cat <<'EOF'
    label = payload.get("name")
    if not label or not isinstance(label, str):
        raise ValueError("name must be a non-empty string")
    label = label.strip().lower()
    listen_port = payload.get("port", 8080)
    if not isinstance(listen_port, int) or listen_port < 1 or listen_port > 65535:
        raise ValueError("port out of range")
    limit = payload.get("timeout", 30.0)
    if limit <= 0:
        raise ValueError("timeout must be positive")
EOF
}
pyservice(){ cat <<'EOF'
def register_service(payload, registry, owner):
    entries = registry.setdefault(owner, [])
    seen = set()
    for existing in entries:
        seen.add(existing["name"])
    if len(entries) >= 50:
        raise RuntimeError("registry full for owner")
    prefix = owner.strip().lower()
    if not prefix:
        raise ValueError("owner is required")
EOF
pyblock; cat <<'EOF'
    key = prefix + "/" + label
    if key in seen:
        raise ValueError("duplicate service")
    entry = {"key": key, "name": label, "port": listen_port, "timeout": limit}
    for existing in entries:
        if existing["port"] == listen_port:
            entry["shared_port"] = True
    entries.append(entry)
    registry["count"] = registry.get("count", 0) + 1
    registry["last"] = key
    metrics = registry.setdefault("metrics", {})
    metrics[prefix] = metrics.get(prefix, 0) + 1
    return entry
EOF
}
pypadding(){ # pypadding A|B — ~30 distinct statements of two different shapes, so the function holding it is >2x the run
    local i
    for i in $( seq 1 15 ); do
        if [ "$1" = A ]; then printf '    w%d = sum(range(%d)) * len(acc)\n    acc.append(w%d - %d)\n' "$i" "$i" "$i" "$(( i * 7 ))"
        else printf '    if owner.endswith("%d"):\n        acc.extend([%d] * %d)\n' "$i" "$i" "$(( i + 2 ))"; fi
    done
}
pyparsebig(){ pyparse | sed '$d'; echo '    acc = []'; pypadding A; echo '    cfg["acc"] = acc'; echo '    return cfg'; }
pyservicebig(){ pyservice | sed '$d'; echo '    acc = []'; pypadding B; echo '    entry["acc"] = acc'; echo '    return entry'; }

tsparse(){ cat <<'EOF'
export function parseConfig(record: Record<string, any> | null): Config {
  if (record === null || record === undefined) {
    throw new Error("record is required");
  }
  let name = record["name"];
  if (typeof name !== "string" || name.length === 0) {
    throw new Error("name must be a non-empty string");
  }
  name = name.trim().toLowerCase();
  const port = record["port"] ?? 8080;
  if (!Number.isInteger(port) || port < 1 || port > 65535) {
    throw new Error("port out of range");
  }
  const timeout = record["timeout"] ?? 30.0;
  if (timeout <= 0) {
    throw new Error("timeout must be positive");
  }
  const tags: string[] = record["tags"] ?? [];
  const cleaned: string[] = [];
  for (let tag of tags) {
    tag = String(tag).trim();
    if (tag.length > 0 && !cleaned.includes(tag)) {
      cleaned.push(tag);
    }
  }
  const cfg = { name, port, timeout, tags: cleaned };
  return cfg;
}
EOF
}
tsservice(){ cat <<'EOF'
export function registerService(payload: Record<string, any>, registry: Registry, owner: string): Entry {
  const entries = registry.entries[owner] ?? (registry.entries[owner] = []);
  const seen = new Set<string>();
  for (const existing of entries) {
    seen.add(existing.name);
  }
  if (entries.length >= 50) {
    throw new Error("registry full for owner");
  }
  const prefix = owner.trim().toLowerCase();
  if (prefix.length === 0) {
    throw new Error("owner is required");
  }
  let label = payload["name"];
  if (typeof label !== "string" || label.length === 0) {
    throw new Error("name must be a non-empty string");
  }
  label = label.trim().toLowerCase();
  const listenPort = payload["port"] ?? 8080;
  if (!Number.isInteger(listenPort) || listenPort < 1 || listenPort > 65535) {
    throw new Error("port out of range");
  }
  const limit = payload["timeout"] ?? 30.0;
  if (limit <= 0) {
    throw new Error("timeout must be positive");
  }
  const key = prefix + "/" + label;
  if (seen.has(key)) {
    throw new Error("duplicate service");
  }
  const entry: Entry = { key, name: label, port: listenPort, timeout: limit, sharedPort: false };
  for (const existing of entries) {
    if (existing.port === listenPort) {
      entry.sharedPort = true;
    }
  }
  entries.push(entry);
  registry.count = (registry.count ?? 0) + 1;
  registry.last = key;
  registry.metrics[prefix] = (registry.metrics[prefix] ?? 0) + 1;
  return entry;
}
EOF
}
pytable(){ # pytable NAME SEED — an assertion table (the same 12 calls, every literal different per SEED) inside its own set-up
    local i; echo "def $1():"
    if [ "$2" = 3 ]; then printf '    clock = FakeClock(start=10)\n    clock.advance(5)\n    assert clock.now() == 15\n'
    else printf '    zone = load_zone("UTC")\n    with frozen(zone) as frame:\n        frame.tick()\n    assert zone.name == "UTC"\n'; fi
    for i in $( seq 1 12 ); do
        printf '    assert fmt_value(%d, "%s%d") == "%s-%d"\n' "$(( i * $2 ))" "k" "$(( i + $2 ))" "v" "$(( i * $2 + 3 ))"
    done
    echo
}

# case NAME BASE-SETUP HEAD-SETUP: BASE-SETUP and HEAD-SETUP are shell snippets run in the repo dir
run_case(){
    local d="$TMP/$1"; mkdir -p "$d"
    ( cd "$d" && git init -q && eval "$2" && git add -A && "${G[@]}" commit -qm base \
      && eval "$3" && git add -A && "${G[@]}" commit -qm head ) || { no "$1: repo setup failed"; return; }
    "$BIN" "$d" --quality-delta=HEAD~1..HEAD --legend=compact >"$TMP/$1.out" 2>"$TMP/$1.err"; echo $? >"$TMP/$1.rc"
    "$BIN" "$d" --clones --legend=compact >"$TMP/$1.clones" 2>"$TMP/$1.clones.err"; echo $? >"$TMP/$1.crc"
}
rows(){ tr '<' '\n' <"$TMP/$1.out" | grep -E '^r kind="(duplication|new-clone-of-reused-helper)"'; }
brows(){ rows "$1" | grep 'block_at='; }
cgroups(){ tr '<' '\n' <"$TMP/$1.clones" | grep -c '^group type="block"'; }
rc(){ cat "$TMP/$1.rc"; }
answered(){ # answered NAME — both runs exited cleanly and printed their root element, so an absence below is evidence
    [ "$( cat "$TMP/$1.crc" )" = 0 ] && grep -q '<clones' "$TMP/$1.clones" && grep -q '<quality-delta' "$TMP/$1.out"
}

run_case py    'pyparse >config.py' 'pyservice >service.py'
run_case ts    'tsparse >config.ts' 'tsservice >service.ts'
run_case minor 'pyparsebig >config.py' 'pyservicebig >service.py'
run_case idiom 'printf "def fmt_value(a, b):\n    return b\n" >fmt.py; pytable test_first 3 >test_fmt.py' 'pytable test_second 5 >>test_fmt.py'
run_case held  'pyparse >config.py; pyservice >service.py' 'echo "VERSION = 2" >version.py'
run_case newnew 'echo "VERSION = 1" >version.py' 'pyparse >config.py; pyservice >service.py'
run_case promoted 'pyparsebig >config.py; pyservicebig >service.py' 'pyparse >config.py; pyparse | sed "s/^def parse_config/def register_service/" >service.py'
run_case promotedctl 'pyparsebig >config.py; printf "def register_service(payload):\n    return payload\n" >service.py' 'pyparse >config.py; pyparse | sed "s/^def parse_config/def register_service/" >service.py'
run_case nested 'pyparse >config.py' '{ echo "def outer(payload, owner):"; echo "    def inner(payload):"; pyblock | sed "s/^/    /"; echo "        return label"; echo "    prefix = owner.strip()"; pyblock; echo "    return inner(payload), prefix, label"; } >outer.py'

seen=0
for c in py ts; do
    n="$( brows $c | wc -l | tr -d ' ' )"; g="$( cgroups $c )"; seen=$(( seen + n ))
    if [ "$n" -ge 1 ] && brows $c | grep -q 'gating="1"' && [ "$( rc $c )" = 2 ] && [ "$g" -ge 1 ]; then
        ok "($c) embedded block: $n block_at= row(s), gating, exit 2, $g --clones block group(s)"
    else no "($c) embedded block: rows=$n clones-groups=$g rc=$( rc $c )"; rows $c; fi
done
n="$( brows minor | wc -l | tr -d ' ' )"; seen=$(( seen + n ))
if [ "$n" -ge 1 ] && ! brows minor | grep -q 'gating="1"' && [ "$( rc minor )" = 0 ]; then ok "(c) minor: $n block_at= row(s), none gating, exit 0"
else no "(c) minor: rows=$n rc=$( rc minor )"; rows minor; fi
n="$( brows idiom | wc -l | tr -d ' ' )"; g="$( cgroups idiom )"; t="$( grep -c 'def test_' "$TMP/idiom/test_fmt.py" )"
if answered idiom && [ "$n" = 0 ] && [ "$g" = 0 ] && [ "$t" = 2 ] && [ "$( rc idiom )" = 0 ]; then ok "(d) assertion table ($t tables seen): no block row, no block group"
else no "(d) idiom: tables=$t rows=$n groups=$g"; rows idiom; fi
n="$( rows held | wc -l | tr -d ' ' )"; g="$( cgroups held )"
if answered held && [ "$n" = 0 ] && [ "$( rc held )" = 0 ] && [ "$g" -ge 1 ]; then ok "(e) held at baseline: no row, exit 0 ($g block group(s) present in --clones)"
else no "(e) held: rows=$n rc=$( rc held ) groups=$g"; rows held; fi
groups_nested="$( tr '<' '\n' <"$TMP/nested.clones" | awk '/^group type="block"/{g=""; on=1} on && /^f n=/{g=g" "$2} /^\/group>/{if(on) print g; on=0}' )"
if answered nested && [ -n "$groups_nested" ] && ! printf '%s\n' "$groups_nested" | grep -q 'n="outer".*n="inner"\|n="inner".*n="outer"'; then
    ok "(f) nested def: $( printf '%s\n' "$groups_nested" | wc -l | tr -d ' ' ) block group(s), none pairs outer with its own nested inner"
else no "(f) nested: groups=[$groups_nested]"; fi
"$BIN" "$TMP/py" --quality-delta=HEAD~1..HEAD --legend=compact >"$TMP/py2.out" 2>/dev/null; rc2=$?
if [ "$rc2" = "$( rc py )" ] && grep -q 'block_at=' "$TMP/py.out" && cmp -s "$TMP/py.out" "$TMP/py2.out"; then ok "(g) deterministic (a block_at= answer)"; else no "(g) py: rc $( rc py ) then $rc2, or no block_at= answer, or the two answers differ"; fi
n="$( brows newnew | wc -l | tr -d ' ' )"; nn="$( brows newnew | grep -c 'origin="new-symbol"' )"
if answered newnew && [ "$n" -ge 1 ] && [ "$nn" = "$n" ] && ! brows newnew | grep -q 'gating="1"' && [ "$( rc newnew )" = 0 ]; then
    ok "(h) new-new: $n block_at= row(s) seen, all origin=\"new-symbol\", none gating, exit 0"
else no "(h) new-new: rows=$n new-symbol=$nn rc=$( rc newnew ) (expected >= 1 row, all new-symbol, none gating, exit 0)"; rows newnew; fi
whole(){ rows "$1" | grep -v 'block_at=' | grep 'members="parse_config | register_service"'; }
# premise: the base of (i) really held a block pair (its --clones at the base)
( cd "$TMP/promoted" && git checkout -q HEAD~1 ) && "$BIN" "$TMP/promoted" --clones --legend=compact >"$TMP/promoted.base.clones" 2>/dev/null
( cd "$TMP/promoted" && git checkout -q - )
bg="$( tr '<' '\n' <"$TMP/promoted.base.clones" | grep -c '^group type="block"' )"
if [ "$bg" -lt 1 ]; then no "(i) premise: the base of the promoted arm holds no block group ($bg), so the arm cannot judge the held set"
elif whole promoted | grep -q 'gating="1"' && [ "$( rc promoted )" = 2 ] && whole promotedctl | grep -q 'gating="1"' && [ "$( rc promotedctl )" = 2 ]; then
    ok "(i) promoted: a base block pair ($bg block group(s) at the base) does not hold the whole-body copy: gating row, exit 2, as its no-block twin"
else no "(i) promoted: rc=$( rc promoted ) whole-row=[$( whole promoted )] / twin rc=$( rc promotedctl ) whole-row=[$( whole promotedctl )]"; rows promoted; fi
[ "$seen" -ge 3 ] || no "premise: saw $seen block_at= rows over the positive arms, expected at least 3"

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; fi
echo "SOME CHECKS FAILED"; exit 1
