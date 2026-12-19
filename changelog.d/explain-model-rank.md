### Added — `--explain-model` prints a learned table; `--explain-rank` says why each row the learned stage 2 scored sits where it does

`ripwire --explain-model[=stage2|ltr]` prints a tree table compiled into the binary as one XML document (`xmllint --format`
indents it). The header gives the table's sha, how it was trained, the leaf scale, the rows it scores, and the switches that turn
it off or swap it. Each feature follows, with what it measures, how many nodes test it and how far it moves scores. A feature no
node tests is labelled `unused="1"` (stage 2's `error_type`). Then comes every tree as nested `<if f= le=>`/`<else>`, each leaf
with its exact fixed-point integer. Like `--legend-dict`, it is answered wherever it stands and nothing else runs.

`--explain-rank` (with `--for` or `--pack-task`, or MCP `explain_rank="head"` or `explain_rank="all"` on `for`, `explore` and `pack_task`) appends a
`<stage2_explain>` block before `</ctx>`. Each row the learned stage-2 pass scored is listed, in its order after the pass, with:
- its exact score, in decimal and as the integer the pass sorted by;
- its place before and after the pass;
- the three features whose path-based (Saabas) credits moved it most, each with the row's value.

The start, the base and the credits sum to the score exactly in integers. The split among features is approximate, and the
block's legend says so. When no learned pass ran, the block says so in `ran="0"` with a reason and lists no row: `RIPWIRE_STAGE2=0`,
the hand blend, a task under 200 characters, or `--no-route`. Without the flag every answer is byte-identical. The block is
outside `est_tokens`.

MCP `tools/list` grows by 212 B, from 40,138 to 40,350, for the `explain_rank` option (`head` or `all`) on `for` and `explore`.

The read-back, `src/learnedtrees.h`, is generic over the `ripwire.*_trees/v1` shape: another learned table reuses it with only its
own feature names. Gate: `test/explainmodelcheck.sh`. It checks four things:
- the dump parses back to `bench/stage2/model.txt` exactly;
- a Python run of the table on the call's own feature dump gives every row's integer score and top-3 features;
- stripping the block gives the default answer byte for byte on `--for`, `--pack-task` and MCP;
- the block is deterministic.
