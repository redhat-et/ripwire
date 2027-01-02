# Replay working-tree ranking

Use Python 3.11+, Git, a full clone and a fresh output path.

```sh
python3 -B test_replay.py "$BIN"
python3 replay.py run --repo "$REPO" --ref "$REF" --bin "$BIN" --scan 30 --episodes 2 --out "$OUT"
python3 replay.py report "$OUT"
```

`run` compares on/off rankings in a disposable clone. It skips missing signatures only if all arms return `early="proven"`. Failures leave completed episodes in `OUT.partial`. `report` rejects incompatible runs and reports recall against unrelated edits (95% bootstrap intervals), named hits and latency.
