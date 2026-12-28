"""Replay adjacent commits against ripwire --for --rows=elements."""
import argparse
import hashlib
import json
import math
import os
import random
import re
import statistics as st
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path

DAY_SECONDS, MAX_FILES, MAX_CHANGED_LINES, NAMES_PER_EPISODE, RESAMPLES = 86400, 12, 1500, 3, 10000
CODE = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".rs", ".py", ".go", ".ts", ".tsx", ".js", ".jsx",
        ".mjs", ".java", ".kt", ".scala", ".rb", ".php", ".lua", ".ex", ".exs", ".sh", ".cs", ".swift", ".m", ".mm"}
TEST_PATH = re.compile(r"(^|/)(tests?|__tests__|specs?|testing)(/|$)|(^|/)(test_|spec_)|[._](test|spec)s?\.|check\.sh$", re.IGNORECASE)
HUNK, WORDS = re.compile(rb"^@@ -(\d+)(?:,(\d+))? \+"), re.compile(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+|\d+")
IDENTITY = {f"GIT_{w}_{k}": v for w in ("AUTHOR", "COMMITTER") for k, v in (("NAME", "replay"), ("EMAIL", "replay@localhost"), ("DATE", "2000-01-01T00:00:00Z"))}
SAFE_GIT = {"GIT_CONFIG_NOSYSTEM": "1", "GIT_CONFIG_GLOBAL": os.devnull, "GIT_ATTR_NOSYSTEM": "1", "GIT_CONFIG_COUNT": "2",
            "GIT_CONFIG_KEY_0": "core.hooksPath", "GIT_CONFIG_VALUE_0": os.devnull, "GIT_CONFIG_KEY_1": "core.fsmonitor",
            "GIT_CONFIG_VALUE_1": "false", "GIT_ALLOW_PROTOCOL": "file", "GIT_NO_LAZY_FETCH": "1", "GIT_NO_REPLACE_OBJECTS": "1",
            "GIT_LITERAL_PATHSPECS": "1", "GIT_OPTIONAL_LOCKS": "0", "LC_ALL": "C"}

environment = lambda: {k: v for k, v in os.environ.items() if not k.startswith(("GIT_", "RIPWIRE_"))} | SAFE_GIT
class AmbiguousSeed(ValueError): pass
class NoSigsPage(RuntimeError): pass

def execute(argv, cwd, env, *, at=False):
    done = subprocess.run(argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL, check=False, capture_output=True, timeout=180)
    if not done.returncode: return done.stdout
    err = done.stderr.decode(errors="replace").strip()
    if at and done.returncode == 1 and not done.stdout:
        pfx = f"ripwire: the at flag's seed '{argv[-1][5:]}' named no location ("
        if err.startswith(pfx) and "\n" not in err:
            why = err[len(pfx):]
            if why.startswith(("no indexed symbol spans line ", "no indexed file matches ")): return None
            if why.endswith("; qualify more of the path)") or " touches more than one definition " in why: raise AmbiguousSeed(err)
    raise RuntimeError(f"{argv!r} exited {done.returncode}: {err}")

git = lambda repo, *a, env=None: execute(["git", *a], repo, environment() | (env or {}))
is_code = lambda p: Path(p).suffix.lower() in CODE and not TEST_PATH.search(p)
bare = lambda n: re.split(r"::|[.#](?=[A-Za-z_])", n)[-1]
nonblank = lambda v: isinstance(v, str) and bool(v.strip())
definition_name = lambda v: v == "" or nonblank(v)
positive = lambda v: type(v) is int and v > 0
valid_arm = lambda n, s: re.fullmatch(r"[\w.-]+", n) and s in ({"RIPWIRE_WORKTREE_PRIOR": "0"}, {"RIPWIRE_WORKTREE_PRIOR": "1"})
recall = lambda rec, state, arm, d: sum(r <= d for r in rec[state][arm]["ranks"]) / rec["targets"]

def line_number(v):
    if not re.fullmatch(r"[1-9][0-9]*", v): raise ValueError(f"invalid line number: {v!r}")
    return int(v)

class Ripwire:
    def __init__(self, binary, tree, cache):
        self.binary, self.tree = binary, tree
        self.env = environment() | {"RIPWIRE_CACHE_DIR": str(cache), "HOME": str(cache), "XDG_CACHE_HOME": str(cache)}
    def ask(self, *args, env=None, at=False): return execute([self.binary, str(self.tree), *args], self.tree, self.env | (env or {}), at=at)
    def page(self, task, env=None):
        q = "@" + task if task.startswith("@") and not re.search(r"[ \t\r\n]", task) else task
        t0 = time.perf_counter()
        return self.parse_page(self.ask(f"--for={q}", "--rows=elements", env=env), q), (time.perf_counter() - t0) * 1000

    @staticmethod
    def parse_page(text, query):
        root = ET.fromstring(text)
        if root.tag != "ctx" or root.get("task") != query or root.find(".//error") is not None or re.search(r"\[working-tree prior:[^\]]*not applied\b", root.get("route", "")):
            raise RuntimeError(f"invalid answer for {query!r}: {text[:300]!r}")
        if root.find("sigs") is None:
            if root.get("early") == "proven":
                raise NoSigsPage(f"proven early answer without <sigs> for {query!r}")
            raise ValueError(f"missing <sigs> for {query!r}: {text[:300]!r}")
        rows, blocks = [], root.findall("sigs") + root.findall("tail")
        if any((b.text or "").strip() or any((r.tail or "").strip() for r in b) for b in [root, *blocks]): raise ValueError("expected element rows, received text")
        for b in blocks:
            for r in b:
                p = r.get("p")
                if not nonblank(p): raise ValueError("invalid row path")
                if r.tag == "d":
                    n = r.get("n")
                    if n == "":
                        sig = r[0].tail if len(r) and r[0].tag == "doc" else r.text
                        if not nonblank(sig) and not any(x and x == r.get("same_as") for _, x, _ in rows): raise ValueError("missing anonymous signature")
                    elif not nonblank(n): raise ValueError("invalid signature row")
                    names, ln = [n], line_number(r.get("l", ""))
                elif r.tag == "t":
                    if len(r) or (r.text or "").strip(): raise ValueError("expected empty tail pointer")
                    names = list(dict.fromkeys(filter(None, [*(r.get("sym", "").split(",")), *(r.get("tsym", "").split(","))])))
                    ln = line_number(r.attrib["l"]) if "l" in r.attrib else 0
                else: raise ValueError(f"unexpected {b.tag} element: {r.tag}")
                if "e" in r.attrib and (not ln or line_number(r.attrib["e"]) < ln): raise ValueError("invalid row range")
                rows.extend((p, nm, ln) for nm in names)
        return rows

    def definition_at(self, path, line):
        text = self.ask(f"--at={path}:{line}", at=True)
        if text is None: return None
        root = ET.fromstring(text); spans = root.findall("s")
        if root.tag != "at" or root.get("p") != path or not spans or line_number(root.attrib["l"]) != line or root.get("chain") != str(len(spans)) or root.get("sym") != spans[-1].get("n"):
            raise ValueError(f"unexpected --at response for {path}:{line}")
        for s in spans:
            name, anchor = s.attrib["n"], line_number(s.attrib["l"])
            if not definition_name(name) or max(anchor, line) > line_number(s.attrib["el"]): raise ValueError(f"invalid span for {path}:{line}")
        return path, bare(name), anchor

    def inventory(self, exclude):
        files, data = {}, json.loads(self.ask("--top-k=1000000", "--json"))
        if data["shown"] != data["symbols"]: raise ValueError("truncated symbol inventory")
        for f in data["r"]:
            for s in f["s"]:
                c = s.get("overloads", 1)
                if type(c) is not int or c < 1: raise ValueError("invalid overload count")
                files.setdefault(bare(s["n"]), Counter())[f["p"]] += c
        amb = {(p, n) for n, ps in files.items() for p, c in ps.items() if c > 1}
        names = sorted((p, n, 0) for n, ps in files.items() if ps.total() == 1 and len(WORDS.findall(n)) > 1 for p in ps if n.isidentifier() and is_code(p) and p not in exclude)
        return names, amb

def commit_pairs(repo, ref, scan):
    log = git(repo, "log", ref, "--no-merges", f"-n{scan}", "-z", "--format=%H%x00%P%x00%ae%x00%at%x00%s", "--")
    if not log: return
    it = iter(log.decode().removesuffix("\0").split("\0"))
    commits = {s: (p, a, int(t), subj.strip()) for s, p, a, t, subj in zip(*[it] * 5, strict=True)}
    for sha, (parent, author, when, subj) in commits.items():
        prev = commits.get(parent)
        if prev and prev[0] and author and prev[1] == author and 0 <= when - prev[2] <= DAY_SECONDS and len(subj) >= 8 and subj.isprintable(): yield parent, prev[0], sha, subj

def changed_files(repo, a, b):
    it = iter(git(repo, "diff", "--raw", "--no-abbrev", "-z", "--no-renames", a, b, "--").split(b"\0")[:-1])
    return {os.fsdecode(p): (k if nw.startswith(b"100") and bef != aft else None) for hdr, p in zip(it, it, strict=True) for _, nw, bef, aft, k in [hdr.split()]}

def targets(rw, repo, prev, sha, files):
    hunks, wanted = [], set()
    for p in files:
        lcnt = None
        for ln in git(repo, "diff", "-U0", "--ignore-space-change", "--ignore-blank-lines", "--no-renames", prev, sha, "--", p).split(b"\n"):
            if m := HUNK.match(ln):
                first, cnt = int(m[1]), int(m[2] or 1)
                if not first: continue
                if not cnt:
                    if lcnt is None: orig = git(repo, "cat-file", "blob", f"{prev}:{p}"); lcnt = orig.count(b"\n") + int(not orig.endswith(b"\n"))
                    if first >= lcnt: continue
                if cnt > MAX_CHANGED_LINES: return []
                lines = [(p, n) for n in range(first, first + (cnt or 2))]; wanted.update(lines)
                if len(wanted) > MAX_CHANGED_LINES: return []
                hunks.append((lines, cnt == 0))
    if not wanted: return []
    first, *rest = sorted(wanted); found = {first: rw.definition_at(*first)}
    with ThreadPoolExecutor(6) as pool: found.update(zip(rest, pool.map(lambda at: rw.definition_at(*at), rest)))
    return sorted({x for lines, ins in hunks for hits in [{found[at] for at in lines}] if not ins or len(hits) == 1 for x in hits - {None}})

set_state = lambda tree, sha, head: (git(tree, "checkout", "-q", "--force", "--detach", sha), git(tree, "clean", "-fdqx"), git(tree, "reset", "-q", "--soft", head))

def unrelated_head(tree, ref, donors, avoid):
    git(tree, "read-tree", ref); used = []
    for p in donors:
        if p in avoid: continue
        last = git(tree, "log", ref, "-n1", "--format=%P", "--", p).split()
        if not last: continue
        old, now = [git(tree, "ls-tree", "-z", r, "--", p).partition(b"\t")[0].split() for r in (last[0].decode(), ref)]
        if old and now and old[0].startswith(b"100") and now[0].startswith(b"100") and old[2] != now[2]:
            git(tree, "update-index", "--cacheinfo", f"{now[0].decode()},{old[2].decode()},{p}"); used.append(p)
    if not used: return None
    return git(tree, "commit-tree", git(tree, "write-tree").decode().strip(), "-p", ref, "-m", "control", env=IDENTITY).decode().strip(), used

def sample(tree, rw, ref, args):
    eps = []
    for prev, parent, sha, subj in commit_pairs(tree, ref, args.scan):
        dirty, edits = changed_files(tree, parent, prev), changed_files(tree, prev, sha)
        if max(len(dirty), len(edits)) > MAX_FILES: continue
        donors, files = [p for p, k in dirty.items() if k in (b"M", b"A") and is_code(p)], [p for p, k in edits.items() if k == b"M" and is_code(p)]
        if not donors or not files or any(not p.isprintable() or p != p.strip() for p in donors + files): continue
        set_state(tree, prev, parent)
        try: gold = targets(rw, tree, prev, sha, files)
        except AmbiguousSeed as exc: print(f"skipping {sha}: {exc}", file=sys.stderr); continue
        if gold:
            eps.append((prev, parent, sha, subj, donors, set(dirty) | set(edits), gold))
            if len(eps) == args.episodes: break
    if not eps: raise ValueError("no eligible episodes in the scanned history")
    return eps

def ranks(rows, gold, ambiguous):
    lines, rem, hits = {(p, n): s for p, n, s in gold}, set(gold), []
    for rank, (p, n, ln) in enumerate(rows, 1):
        key = p, bare(n)
        if key not in lines or (not ln and key in ambiguous): continue
        t = (*key, ln if ln and lines[key] else lines[key])
        if t in rem: hits.append(rank); rem.remove(t)
    return hits

def ask_arms(rw, arms, task, gold, amb):
    # Warm the index, but classify every measured arm before dropping an unscorable query.
    try:
        rw.page(task)
    except NoSigsPage:
        pass
    res = {}
    for name in random.Random(task).sample(list(arms), len(arms)):
        try:
            res[name] = rw.page(task, arms[name])
        except NoSigsPage:
            continue
    return paired_scores(arms, task, res, gold, amb)

def paired_scores(arms, task, res, gold, amb):
    if not res:
        raise NoSigsPage(f"all arms ended early for {task!r}")
    if res.keys() != arms.keys():
        raise ValueError(f"inconsistent early answers for {task!r}: {sorted(arms.keys() - res.keys())}")
    return {n: {"ranks": ranks(rows, gold, amb), "moved": rows != res["off"][0], "ms": round(ms, 3)} for n in arms for rows, ms in [res[n]]}

@contextmanager
def checkpoint(path):
    part = Path(f"{path}.partial")
    if os.path.lexists(part):
        raise FileExistsError(f"partial checkpoint already exists: {part}")
    with part.open("x", encoding="utf-8") as stream:
        yield stream
    # Only a normally completed run can publish or remove its own checkpoint.
    if part.stat().st_size == 0:
        part.unlink()
        raise RuntimeError("all episodes skipped (no <sigs> answers)")
    os.link(part, path)
    part.unlink()

def run(args):
    repo, binary = Path(args.repo).resolve(strict=True), Path(args.bin).resolve(strict=True); arms = {"off": {}}
    for spec in args.arm or ["on:RIPWIRE_WORKTREE_PRIOR=1"]:
        n, _, s = spec.partition(":"); k, _, v = s.partition("=")
        if n in arms or not valid_arm(n, {k: v}): raise ValueError(f"expected distinct NAME:RIPWIRE_WORKTREE_PRIOR=0|1, got {spec!r}")
        arms[n] = {k: v}
    if args.scan <= 0 or args.episodes <= 0 or not args.ref.strip(): raise ValueError("invalid --scan, --episodes, or --ref")
    if os.path.lexists(args.out): raise FileExistsError(f"output already exists: {args.out}")
    if git(repo, "rev-parse", "--is-shallow-repository").strip() != b"false": raise ValueError("--repo requires a full local clone")
    ref = git(repo, "rev-parse", "--verify", "--end-of-options", f"{args.ref}^{{commit}}").decode().strip()
    if not re.fullmatch(r"[0-9a-f]{40}(?:[0-9a-f]{24})?", ref): raise ValueError("expected a single full commit ID")
    with binary.open("rb") as exe: digest = hashlib.file_digest(exe, "sha256").hexdigest()
    roots = sorted(git(repo, "rev-list", ref, "--max-parents=0", "--").decode().splitlines())
    if not roots: raise ValueError("no root commit for the selected history")
    cfg = {"repo": repo.name, "repo_id": "+".join(roots), "ref": ref, "scan": args.scan, "episodes": args.episodes, "arms": arms, "binary_sha256": digest, "rows": "elements"}
    with tempfile.TemporaryDirectory(prefix="rw_worktree_prior_") as tmp:
        scratch = Path(tmp).resolve(); tree, cache = scratch / "tree", scratch / "cache"; cache.mkdir()
        git(scratch, "clone", "--local", "--no-hardlinks", "--no-checkout", "--template=", "--", str(repo), str(tree))
        rw = Ripwire(str(binary), tree, cache); eps = sample(tree, rw, ref, args)
        skipped_eps, skipped_named = 0, 0
        with checkpoint(args.out) as out:
            for i, (prev, parent, sha, subj, donors, excl, gold) in enumerate(eps):
                set_state(tree, prev, parent); names, amb = rw.inventory(excl)
                try:
                    nat = ask_arms(rw, arms, subj, gold, amb)
                except NoSigsPage as exc:
                    skipped_eps += 1; print(f"skipping episode {sha}: {exc}", file=sys.stderr, flush=True); continue
                rec = {**cfg, "prev": prev, "sha": sha, "task": subj, "targets": len(gold), "gold": gold, "natural": nat, "named": []}
                for p, n, ln in random.Random(sha).sample(names, min(NAMES_PER_EPISODE, len(names))):
                    try:
                        got = ask_arms(rw, arms, f"{subj} ({n})", [(p, n, ln)], amb)
                    except NoSigsPage as exc:
                        skipped_named += 1; print(f"skipping named probe {n} in {sha}: {exc}", file=sys.stderr, flush=True); continue
                    rec["named"].append({"name": n, "path": p, "rank": {a: next(iter(r["ranks"]), None) for a, r in got.items()}})
                half = max(1, len(eps) // 2)
                for step in [*range(half, len(eps)), *range(1, half)]:
                    donor = eps[(i + step) % len(eps)]
                    if ctrl := unrelated_head(tree, prev, donor[4], excl):
                        set_state(tree, prev, ctrl[0])
                        try:
                            rec.update(donor=donor[2], control_paths=ctrl[1], control=ask_arms(rw, arms, subj, gold, amb))
                        except NoSigsPage as exc:
                            print(f"skipping control for {sha}: {exc}", file=sys.stderr, flush=True)
                        break
                out.write(json.dumps(rec, allow_nan=False) + "\n"); out.flush()
                print(f"{cfg['repo']}: {i + 1}/{len(eps)}", file=sys.stderr, flush=True)
        if skipped_eps or skipped_named:
            print(f"{cfg['repo']}: skipped {skipped_eps} episode(s) and {skipped_named} named probe(s) without <sigs>", file=sys.stderr, flush=True)

def validate_record(rec):
    arms, ref, gold, roots = rec["arms"], rec["ref"], rec["gold"], rec["repo_id"].split("+")
    ids = [*roots, rec["sha"], rec["prev"], ref] + ([rec["donor"]] if "control" in rec else [])
    if (rec["rows"] != "elements" or arms["off"] != {} or len(arms) < 2 or any(not valid_arm(a, s) for a, s in arms.items() if a != "off")
            or ("control" not in rec and ("control_paths" in rec or "donor" in rec))
            or len(ref) not in (40, 64) or roots != sorted(set(roots)) or rec["prev"] == rec["sha"] or any(len(i) != len(ref) or not re.fullmatch("[0-9a-f]+", i) for i in ids)
            or not re.fullmatch("[0-9a-f]{64}", rec["binary_sha256"]) or not nonblank(rec["repo"]) or not nonblank(rec["task"])
            or not positive(rec["scan"]) or not positive(rec["episodes"]) or not isinstance(gold, list) or not positive(rec["targets"]) or rec["targets"] != len(gold)
            or any(not isinstance(x, list) or len(x) != 3 or not nonblank(x[0]) or not definition_name(x[1]) or not positive(x[2]) for x in gold)
            or len(set(map(tuple, gold))) != len(gold) or not isinstance(rec["named"], list) or len(rec["named"]) > NAMES_PER_EPISODE):
        raise ValueError("invalid replay record")
    if "control" in rec:
        ps = rec["control_paths"]
        if rec["donor"] == rec["sha"] or not isinstance(ps, list) or not ps or not all(map(nonblank, ps)) or len(set(ps)) != len(ps): raise ValueError("invalid control")
    seen_n = set()
    for nm in rec["named"]:
        if not nonblank(nm["path"]) or not nonblank(nm["name"]) or nm["name"] in seen_n or nm["rank"].keys() != arms.keys() or any(r is not None and not positive(r) for r in nm["rank"].values()):
            raise ValueError("invalid named sample")
        seen_n.add(nm["name"])
    for st_name in (["natural", "control"] if "control" in rec else ["natural"]):
        sc = rec[st_name]
        if sc.keys() != arms.keys(): raise ValueError(f"unmatched {st_name} arms")
        for a, res in sc.items():
            h, ms, mv = res["ranks"], res["ms"], res["moved"]
            if (not isinstance(h, list) or len(h) > rec["targets"] or not all(map(positive, h)) or h != sorted(set(h))
                    or type(ms) not in (int, float) or not math.isfinite(ms) or ms < 0 or type(mv) is not bool or (a == "off" and mv) or (not mv and h != sc["off"]["ranks"])):
                raise ValueError(f"invalid measurement for {st_name}/{a}")

def read_records(files):
    recs, seen, pins, first = [], set(), {}, None
    for path in files:
        with open(path, "rb") as src:
            for num, line in enumerate(src, 1):
                try:
                    rec = json.loads(line.decode("utf-8")); validate_record(rec)
                    h, cfg = rec["repo_id"], (rec["arms"], rec["binary_sha256"])
                    if (h, rec["sha"]) in seen or pins.setdefault(h, rec["ref"]) != rec["ref"] or (recs and cfg != first): raise ValueError("duplicate episode or incompatible runs")
                    first = cfg; seen.add((h, rec["sha"])); recs.append(rec)
                except (ValueError, KeyError, TypeError, AttributeError, OverflowError) as exc: raise ValueError(f"{path}:{num}: {exc}") from exc
            if not src.tell(): raise ValueError(f"empty result file: {path}")
    return sorted(recs, key=lambda r: (r["repo"], r["repo_id"], r["sha"]))

def interval(by_repo):
    groups = [g for g in by_repo.values() if g]; vals = [v for g in groups for v in g]; est = f"{st.mean(vals) * 100:+.1f}"
    if len(vals) < 3 or len(set(vals)) == 1: return est + " [interval unavailable]"
    rng = random.Random(1099)
    if len(groups) == 1: draws = (sum(rng.choices(groups[0], k=len(groups[0]))) / len(groups[0]) for _ in range(RESAMPLES))
    else: draws = (sum(sum(rng.choices(g, k=len(g))) for g in p) / sum(len(g) for g in p) for _ in range(RESAMPLES) for p in [rng.choices(groups, k=len(groups))])
    cuts = st.quantiles(draws, n=40, method="inclusive")
    return f"{est} [{cuts[0] * 100:+.1f}, {cuts[-1] * 100:+.1f}]"

def report(args):
    recs = read_records(args.files); hist = {r["repo_id"]: (r["repo"], r["ref"]) for r in recs}; cnt = Counter(n for n, _ in hist.values()); repos = {}
    for k, (n, ref) in hist.items():
        lbl = n if cnt[n] == 1 else f"{n}@{ref}"
        while lbl in repos.values(): lbl += "#"
        repos[k] = lbl
    ctrl = [r for r in recs if "control" in r]
    def comp(rows, arm, states):
        def paired(d):
            g = {}
            for r in rows: ef = [recall(r, s, arm, d) - recall(r, s, "off", d) for s in states]; g.setdefault(r["repo_id"], []).append(ef[0] - sum(ef[1:]))
            return interval(g)
        return f"page 1 {paired(math.inf)} | first ten {paired(10)}"
    print(f"{len(recs)} episodes ({len(ctrl)} with a control) from {', '.join(sorted(repos.values()))}; --rows=elements")
    print(f"natural recall with the prior off: page 1 {st.mean(recall(r, 'natural', 'off', math.inf) for r in recs) * 100:.1f}%, first ten {st.mean(recall(r, 'natural', 'off', 10) for r in recs) * 100:.1f}%")
    for arm in (a for a in recs[0]["natural"] if a != "off"):
        print(f"\n{arm} (RIPWIRE_WORKTREE_PRIOR={recs[0]['arms'][arm]['RIPWIRE_WORKTREE_PRIOR']}) against off, percentage points of recall, 95% bootstrap interval where available")
        for s, rows in (("natural", recs), ("control", ctrl)):
            if rows: print(f"  {s}: {comp(rows, arm, [s])} | answers moved {st.mean(r[s][arm]['moved'] for r in rows) * 100:.0f}%")
        print("  natural effect minus control effect: " + comp(ctrl, arm, ["natural", "control"]) if ctrl else "  control: unavailable")
        names = [n["rank"] for r in recs for n in r["named"]]
        print(f"  named: {sum(n['off'] == 1 for n in names)} of {len(names)} first with the prior off, {sum(n['off'] == 1 and n[arm] != 1 for n in names)} of those lost")
        for lbl, grp in (("all natural queries", [r["natural"] for r in recs]), ("moved natural answers", [r["natural"] for r in recs if r["natural"][arm]["moved"]])):
            print(f"  {lbl} ({len(grp)}): median paired change {st.median(r[arm]['ms'] - r['off']['ms'] for r in grp):+.1f} ms, median off {st.median(r['off']['ms'] for r in grp):.1f} ms" if grp else "  latency change: unavailable (no natural answers moved)")
        for h, repo in sorted(repos.items(), key=lambda x: x[1]):
            print(f"  {repo} natural page 1: {st.mean(recall(r, 'natural', arm, math.inf) - recall(r, 'natural', 'off', math.inf) for r in recs if r['repo_id'] == h) * 100:+.1f}")

def main():
    p = argparse.ArgumentParser(description=__doc__); sub = p.add_subparsers(required=True)
    r = sub.add_parser("run")
    for flag in ("--repo", "--ref", "--bin", "--out"):
        r.add_argument(flag, required=True)
    r.add_argument("--episodes", type=int, default=60)
    r.add_argument("--scan", type=int, default=3000)
    r.add_argument("--arm", action="append", metavar="NAME:RIPWIRE_WORKTREE_PRIOR=0|1")
    r.set_defaults(call=run); rp = sub.add_parser("report"); rp.add_argument("files", nargs="+"); rp.set_defaults(call=report)
    args = p.parse_args()
    try: args.call(args)
    except (OSError, RuntimeError, subprocess.TimeoutExpired, ValueError, ET.ParseError, KeyError, TypeError, AttributeError) as exc: p.exit(1, f"replay: {exc}\n")

if __name__ == "__main__": main()
