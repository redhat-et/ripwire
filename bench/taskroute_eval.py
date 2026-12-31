#!/usr/bin/env python3
"""Held-out command-routing evaluator: precision, harm, specificity, and coverage stay separate."""

from __future__ import annotations

import argparse
import csv
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path


def run(cmd: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=cwd, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)


def make_repo(base: Path) -> Path:
    repo = base / "route-eval-repo"
    repo.mkdir()
    run(["git", "init", "-q"], repo)
    run(["git", "config", "user.email", "ripwire@example.invalid"], repo)
    run(["git", "config", "user.name", "ripwire-eval"], repo)
    (repo / "router.cpp").write_text(
        """int alphaNode() { return 1; }
int betaNode() { return alphaNode(); }
int gammaNode() { return betaNode(); }
int targetSymbol() { return gammaNode(); }
int CacheNode() { return targetSymbol(); }
int HttpClient() { return CacheNode(); }
int StorageDriver() { return HttpClient(); }
int parseConfigValue() { return StorageDriver(); }
int renderXmlRow() { return parseConfigValue(); }
int sendRequest() { return renderXmlRow(); }
int cacheValue() { return sendRequest(); }
int classify() { return cacheValue(); }
int report() { return classify(); }
int patch() { return report(); }
int header() { return patch(); }
int prefix() { return header(); }
int audit() { return prefix(); }
int release() { return audit(); }
int target() { return release(); }
int binary() { return target(); }
// Single-word CAPITALIZED classes, no camel seam: the routing-noise round's collision class (2026-09-19).
class A {}; class E {}; class Fix {}; class Report {};
class Summary {}; class Lane {}; class WORK {}; class Split {};
""",
        encoding="utf-8",
    )
    # Ordinary English words that are ALSO indexed names are the collision class the weak symbol tier
    # draws its false positives from, and until 2026-09-10 this fixture repo had none: every name here
    # was camelCase or Pascal, so no corpus row could exercise the tier at all. The nine lowercase
    # functions above are the CODE half of the class; the config keys below are the t="sec" half (a JSON
    # key or a markdown heading — the kind an English word collides with most often, and the kind
    # --expand answers with a line of config rather than a definition).
    (repo / "package.json").write_text(
        """{
  "name": "route-eval-fixture",
  "version": "1.2.3",
  "license": "MIT",
  "summary": "fixture package for the routing evaluator",
  "agent": "ripwire-eval",
  "author": "ripwire",
  "notes": "keys here index as t=sec symbols, never as code"
}
""",
        encoding="utf-8",
    )
    # A SUBDIRECTORY, because the recency route's directory scope needs one: "what changed in storage"
    # may only compose a scope when the corpus really holds that directory. Both names are camelCase and
    # appear in no prompt, so no row's symbol resolution changes (the 225 pre-existing rows are
    # byte-identical on status/intent across this addition).
    (repo / "storage").mkdir()
    (repo / "storage" / "queue.cpp").write_text(
        """int flushPending() { return 1; }
int drainPending() { return flushPending(); }
""",
        encoding="utf-8",
    )
    # The one named skill file a corpus row asks to vet (tools/helper.md): --scan-skill=FILE is recommended only for a file that is
    # there (AUDIT-1227 F8), so the fixture holds it.
    (repo / "tools").mkdir()
    (repo / "tools" / "helper.md").write_text("a skill file the scan-skill rows vet\n", encoding="utf-8")
    run(["git", "add", "router.cpp", "package.json", "storage/queue.cpp", "tools/helper.md"], repo)
    run(["git", "commit", "-qm", "base"], repo)
    return repo


def set_state(repo: Path, dirty: bool) -> None:
    run(["git", "restore", "router.cpp"], repo)
    if dirty:
        with (repo / "router.cpp").open("a", encoding="utf-8") as out:
            out.write("\n// dirty route fixture\n")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bin", required=True, type=Path)
    parser.add_argument("--corpus", required=True, type=Path)
    parser.add_argument("--split", choices=("test", "dev", "all"), default="test")
    args = parser.parse_args()
    binary = args.bin.resolve()

    with args.corpus.open(encoding="utf-8", newline="") as src:
        rows = list(csv.DictReader(src, delimiter="\t"))
    if args.split != "all":
        rows = [row for row in rows if row["split"] == args.split]

    total = correct = recommended = recommended_correct = harmful = 0
    actionable = actionable_recommended = negatives = negative_abstained = 0
    confusion: dict[tuple[str, str], int] = {}
    with tempfile.TemporaryDirectory(prefix="ripwire-taskroute-") as temp:
        repo = make_repo(Path(temp))
        for row in rows:
            set_state(repo, row["state"] == "dirty")
            prompt = row["prompt"].replace("\\n", "\n")
            proc = run([str(binary), str(repo), "--no-cache", f"--help-task={prompt}"])
            if proc.returncode != 0:
                got = f"exit-{proc.returncode}"
                status = "error"
            else:
                root = ET.fromstring(proc.stdout)
                status = root.attrib["status"]
                choice = root.find("choice")
                got = choice.attrib["intent"] if choice is not None and status == "recommend" else status

            expected = set(row["permitted"].split(";"))
            is_negative = expected == {"abstain"}
            is_correct = (status == "abstain") if is_negative else (status == "recommend" and got in expected)
            total += 1
            correct += int(is_correct)
            confusion[(row["permitted"], got)] = confusion.get((row["permitted"], got), 0) + 1
            if is_negative:
                negatives += 1
                negative_abstained += int(status == "abstain")
            else:
                actionable += 1
                actionable_recommended += int(status == "recommend")
            if status == "recommend":
                recommended += 1
                recommended_correct += int(is_correct)
                harmful += int(not is_correct)

    precision = recommended_correct / recommended if recommended else 0.0
    harm = harmful / total if total else 1.0
    specificity = negative_abstained / negatives if negatives else 0.0
    coverage = actionable_recommended / actionable if actionable else 0.0
    accuracy = correct / total if total else 0.0
    print(f"taskroute-eval split={args.split} rows={total} accuracy={accuracy:.3f} precision={precision:.3f} "
          f"harmful={harm:.3f} negative_specificity={specificity:.3f} coverage={coverage:.3f}")
    for (want, got), count in sorted(confusion.items()):
        if want != got:
            print(f"  confusion want={want} got={got} n={count}")

    return 0 if precision >= 0.90 and harm <= 0.02 and specificity >= 0.90 else 1


if __name__ == "__main__":
    raise SystemExit(main())
