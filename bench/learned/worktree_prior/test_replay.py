"""Run with python3 -B test_replay.py /path/to/ripwire."""
import argparse
import contextlib
import hashlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import replay


class ReplayTest(unittest.TestCase):
    def test_end_to_end_replay_and_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve(); repo, out = root / "source", root / "result.jsonl"; repo.mkdir()
            binary = Path(os.environ["RIPWIRE_BIN"]).resolve(); genv = replay.environment() | replay.IDENTITY
            git = lambda *a: subprocess.check_output(["git", *a], cwd=repo, env=genv)
            def commit(subj, **files):
                for p, c in files.items(): (repo / p).write_text(c, encoding="utf-8")
                git("add", "-A"); git("commit", "-qm", subj); return git("rev-parse", "HEAD").decode().strip()
            git("init", "-q", "--template="); path = "a [x] & b.py"
            owners = "class Alpha:\n    def run_task(self):\n        return 1\n\nclass Beta:\n    def run_task(self):\n        return 2\n"
            dock, edge = "def lease_dock():\n    return 0\n", "def edge_case():\n    return 1\n\ndef another_case():\n    return 2\n"
            hist = commit("base", **{path: owners, "dock.py": dock, "name.py": "def route_parcel():\n    return 1\n"})
            commit("seed", **{"dock.py": dock.replace("0", "1")}); prev = owners.replace("return 1", "return 3"); commit("edit", **{path: prev, "edge.py": edge})
            commit("adjust run task", **{path: prev.replace("return 2", "return 4"), "edge.py": "# before\n" + edge.replace("return 1", "return  1").replace("\n\n", "\n# gap\n\n") + "# after\n"})
            commit("dock", **{"dock.py": dock.replace("0", "2")}); pin = commit("@missing-task-file", **{"dock.py": dock.replace("0", "3")}); git("tag", "sample", pin)
            commit("change both methods", **{path: owners}); git("worktree", "add", "-q", "--detach", str(root / "peer"))
            (repo / path).write_text("staged"); git("add", path); (repo / path).write_text("unstaged")
            hook = repo / ".git/hooks/post-checkout"; hook.parent.mkdir(exist_ok=True); hook.write_text('#!/bin/sh\ntouch "$MARKER"\nexit 7\n'); hook.chmod(0o755); git("config", "core.hooksPath", str(hook.parent))
            marker = root / "hook-ran"
            env = dict(os.environ, MARKER=str(marker), GIT_DIR=str(repo / ".git"), GIT_WORK_TREE=str(repo), GIT_INDEX_FILE=str(repo / ".git/index"),
                       GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0="core.hooksPath", GIT_CONFIG_VALUE_0=str(hook.parent), RIPWIRE_WORKTREE_PRIOR="invalid", TMPDIR=str(root))
            snap = lambda: (git("worktree", "list", "--porcelain"), git("show-ref"), git("count-objects"), (repo / ".git/index").read_bytes(), (repo / path).read_bytes())
            def cli(*a, status=0):
                d = subprocess.run([sys.executable, str(Path(replay.__file__).resolve()), *a], env=env, cwd=root, check=False, capture_output=True, text=True, timeout=60)
                self.assertEqual(d.returncode, status, d.stderr); self.assertNotIn("Traceback", d.stderr); return d.stdout if not status else d.stderr
            before, base = snap(), ["run", "--repo", str(repo), "--bin", str(binary), "--out", str(out), "--scan", "6"]
            cli(*base, "--ref", "sample", "--episodes", "2"); saved = out.read_bytes(); a, b = map(json.loads, saved.splitlines())
            self.assertEqual((a["ref"], a["sha"], a["task"], a["repo_id"]), (pin, pin, "@missing-task-file", hist))
            with binary.open("rb") as f: self.assertEqual(a["binary_sha256"], hashlib.file_digest(f, "sha256").hexdigest())
            self.assertEqual((a["control_paths"], b["control_paths"], b["gold"], b["natural"]["off"]["ranks"]), ([path, "edge.py"], ["dock.py"], [[path, "run_task", 6]], [2]))
            self.assertIn("route_parcel", {n["name"] for n in b["named"]})
            rep = cli("report", str(out))
            for s in ("2 with a control", "on (RIPWIRE_WORKTREE_PRIOR=1) against off", "natural effect minus control effect: page 1"): self.assertIn(s, rep)
            self.assertIn("already exists", cli(*base, "--ref", pin, status=1)); self.assertEqual(out.read_bytes(), saved)
            cli("report", str(out), str(out), status=1); out.write_bytes(b""); self.assertIn("empty result", cli("report", str(out), status=1))
            out.write_bytes(saved.splitlines()[0] + b"\n\xff"); self.assertIn("result.jsonl:2:", cli("report", str(out), status=1))
            out.unlink()
            partial = Path(f"{out}.partial")
            partial.write_bytes(saved)
            self.assertIn("checkpoint already exists", cli(*base, "--ref", pin, status=1))
            self.assertFalse(out.exists())
            self.assertEqual(partial.read_bytes(), saved)
            partial.unlink()
            cli(*base, "--ref", "bad-ref", status=1); cli(*base, "--ref", pin, "--arm", "off:PATH=.", status=1)
            self.assertIn("no eligible", cli(*base, "--ref", pin, "--scan", "1", status=1)); self.assertFalse(out.exists())
            cli(*base, "--ref", "HEAD", "--episodes", "1", "--arm", "zero:RIPWIRE_WORKTREE_PRIOR=0"); self.assertEqual(json.loads(out.read_bytes())["targets"], 2)
            r0 = cli("report", str(out))
            for s in ("zero (RIPWIRE_WORKTREE_PRIOR=0) against off", "control: unavailable", "no natural answers moved", "interval unavailable"): self.assertIn(s, r0)
            self.assertEqual(snap(), before); self.assertFalse(marker.exists()); self.assertFalse(list(root.glob("rw_worktree_prior_*")))

    def test_anonymous_multiline_and_overloads(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve(); repo, out = root / "source", root / "result.jsonl"; repo.mkdir(); replay.git(repo, "init", "-q", "--template=")
            hdr = "struct Parcel {\n    enum : unsigned {\n        Packed = 1,\n        Delivered = 2\n    };\n};\nint\nrouteParcel(int n) { return n; }\n"
            for subj, txt in (("base", hdr.replace("Delivered = 2", "Delivered = 4")), ("seed", hdr), ("adjust parcel & packed", hdr.replace("Packed = 1", "Packed = 8").replace("int\n", "long\n"))):
                (repo / "parcel.h").write_text(txt, encoding="utf-8"); replay.git(repo, "add", "parcel.h"); replay.git(repo, "commit", "-qm", subj, env=replay.IDENTITY)
            cli = [sys.executable, replay.__file__]
            subprocess.run([*cli, "run", "--repo", repo, "--ref", "HEAD", "--bin", os.environ["RIPWIRE_BIN"], "--out", out], check=True, capture_output=True, timeout=60)
            row = json.loads(out.read_bytes())
            self.assertEqual((row["gold"], row["natural"]["off"]["ranks"]), ([["parcel.h", "", 2], ["parcel.h", "routeParcel", 8]], [1, 3]))
            self.assertIn("page 1 100.0%", subprocess.check_output([*cli, "report", out], text=True, timeout=60))
            tree, cache = root / "ov", root / "c"; tree.mkdir(); cache.mkdir()
            (tree / "w.cpp").write_text("int writeChunk(int n){return n;}\ndouble writeChunk(double n){return n;}\nint endStream(int n){return n;}\n")
            names, amb = replay.Ripwire(str(Path(os.environ["RIPWIRE_BIN"]).resolve()), tree, cache).inventory(set())
            self.assertIn(("w.cpp", "endStream", 0), names); self.assertNotIn(("w.cpp", "writeChunk", 0), names); self.assertIn(("w.cpp", "writeChunk"), amb)
            self.assertEqual(replay.ranks([("w.cpp", "writeChunk", 0), ("w.cpp", "writeChunk", 2)], [("w.cpp", "writeChunk", 2)], amb), [2])

    def test_empty_run_can_retry_without_losing_a_checkpoint(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "result.jsonl"
            part = Path(f"{out}.partial")
            with self.assertRaisesRegex(RuntimeError, "all episodes skipped"), replay.checkpoint(out):
                pass
            self.assertFalse(part.exists() or out.exists())
            with self.assertRaises(InterruptedError), replay.checkpoint(out) as stream:
                stream.write("one episode\n")
                raise InterruptedError
            with self.assertRaises(FileExistsError), replay.checkpoint(out):
                self.fail("overwrote a checkpoint")
            self.assertEqual(part.read_text(), "one episode\n")
            self.assertFalse(out.exists())

    def test_only_matching_early_answers_can_be_skipped(self):
        arms = {"off": {}, "on": {"RIPWIRE_WORKTREE_PRIOR": "1"}}
        rows = replay.Ripwire.parse_page('<ctx task="q"><sigs/></ctx>', "q")
        for name in arms:
            with self.assertRaisesRegex(ValueError, "inconsistent early answers"):
                replay.paired_scores(arms, "q", {name: (rows, 1)}, [], set())
        with self.assertRaises(replay.NoSigsPage):
            replay.paired_scores(arms, "q", {}, [], set())

    def test_dispatch_rejects_a_single_early_arm_in_either_order(self):
        tree = Path(__file__).resolve().parents[3] / "test/forcallerhopfix/py"
        with tempfile.TemporaryDirectory() as cache:
            rw = replay.Ripwire(str(Path(os.environ["RIPWIRE_BIN"]).resolve()), tree, Path(cache).resolve())
            rw.env["RIPWIRE_QSUBJECT"] = "report"
            task = "Who calls handle_job?"
            full = {"RIPWIRE_NO_CALLER_HOP": "1"}
            with self.assertRaises(replay.NoSigsPage):
                rw.page(task)
            self.assertTrue(rw.page(task, full)[0])
            for early, other in (("off", "on"), ("on", "off")):
                arms = {"off": {}, "on": {}}
                arms[other] = full
                with self.subTest(early=early), self.assertRaisesRegex(ValueError, "inconsistent early answers"):
                    replay.ask_arms(rw, arms, task, [], set())

    def test_contracts_and_validation(self):
        for xml in ('<ctx task="q" route="[working-tree prior: no git diff to read, not applied]"><sigs/></ctx>', '<ctx task="q"><sigs><d p="a.py" l="1" n="run"/>stray</sigs></ctx>',
                    '<ctx task="q"><sigs><d p="a" l="1" n=""><doc>i</doc></d></sigs></ctx>', '<ctx task="q"><sigs><d p="a" n="x" l="2" e="1"/></sigs></ctx>'):
            with self.assertRaises((RuntimeError, ValueError)): replay.Ripwire.parse_page(xml, "q")
        for xml in ('<ctx task="q"/>', '<ctx task="q" early="other"><subject/></ctx>'):
            with self.assertRaises(ValueError):
                replay.Ripwire.parse_page(xml, "q")
        with self.assertRaises(replay.NoSigsPage):
            replay.Ripwire.parse_page('<ctx task="q" early="proven"><subject/></ctx>', "q")
        for attr in ('sym="helper" tsym="run_task"', 'sym="helper,run_task"'):
            self.assertEqual(replay.ranks(replay.Ripwire.parse_page(f'<ctx task="q"><sigs/><tail><t p="a.py" {attr}/></tail></ctx>', "q"), [("a.py", "run_task", 5)], set()), [2])
        base = lambda: {"repo": "demo", "repo_id": "a" * 40, "ref": "b" * 40, "sha": "b" * 40, "prev": "d" * 40, "task": "edit code", "scan": 30, "episodes": 3, "binary_sha256": "e" * 64,
                        "rows": "elements", "arms": {"off": {}, "on": {"RIPWIRE_WORKTREE_PRIOR": "1"}}, "targets": 2, "gold": [["a.py", "run", 1], ["a.py", "run", 4]], "named": [],
                        "natural": {"off": {"ranks": [10], "moved": False, "ms": 1}, "on": {"ranks": [2, 11], "moved": True, "ms": 2.5}}}
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "res"; a, b, c = base(), base(), base(); b["sha"] = "c" * 40; c.update(repo_id="f" * 40, ref="b" * 39 + "c", sha="b" * 39 + "c"); c["natural"]["on"]["ranks"] = []
            for r, o, n in ((a, 1, 10), (b, 99, 101), (c, 100, 200)): r["natural"]["off"]["ms"], r["natural"]["on"]["ms"] = o, n
            src.write_text("\n".join(map(json.dumps, (a, b, c))))
            with contextlib.redirect_stdout(io.StringIO()) as buf: replay.report(argparse.Namespace(files=[src]))
            for s in ("natural: page 1 +16.7 [-50.0, +50.0]", "all natural queries (3): median paired change +9.0 ms, median off 99.0 ms", "moved natural answers (3): median paired change +9.0 ms", f"demo@{a['ref']} natural page 1: +50.0"):
                self.assertIn(s, buf.getvalue())
            self.assertIn("[interval unavailable]", replay.interval({"r1": [0.5, 0.5, 0.5]})); self.assertNotIn("[interval unavailable]", replay.interval({"r1": [0.0, 0.0], "r2": [1.0, 1.0]}))
            for k, v in (("ref", ""), ("binary_sha256", "a" * 40), ("arms", {"off": {}, "on": {"PATH": "1"}}), ("donor", "c" * 40)):
                src.write_text(json.dumps(base() | {k: v}))
                with self.assertRaises(ValueError): replay.read_records([src])

if __name__ == "__main__":
    if len(sys.argv) != 2: sys.exit("usage: test_replay.py RIPWIRE")
    os.environ["RIPWIRE_BIN"] = sys.argv.pop(); unittest.main()
