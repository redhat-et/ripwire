### Documented — two `--help` corrections: the range form of `--quality-delta` and the SystemVerilog opt-in

The `--quality-delta=REV|A..B` entry called its output "the same 15-kind report". The bare form runs 16 kinds and the
range form runs 15 (it cannot measure `short-horizon-churn`, as the same entry says a few lines further down), so
"the same 15-kind report" read as if the bare form had 15. The count is gone: "the same report between two commits".
The `--skipped` entry now says how to get a grammar for the most common `why=unsupported-ext` surprise in hardware
repositories: `.sv/.svh/.vh: build with -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON`. Help text only: no per-call legend,
answer or exit code changes. `docs/COMMANDS.md` is regenerated from that help.
