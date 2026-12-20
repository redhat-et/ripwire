### Added — stage 2 computes eight structure columns; a learned table may read 22 to 30 features

Stage 2's feature vector grows from 22 to 30 columns. The 8 new columns read only the neighbourhood's own rows:
- `nested` and `n_inner`: a row inside a function or method of the same file, and a function's count of such rows (by `Symbol::loc`).
- `twin_files`, `twin_otherdir` and `twin_bigger`: other files hold a row of the same leaf name; one sits in another directory; one
  has a larger body.
- `decl_def_elsewhere`: a small C/C++ header row defined in a non-header C-family file.
- `file_twin_share` and `file_twin_files`: per file, the share of rows that have a twin, and how many other files they point to.

A `ripwire.stage2_trees/v1` table now declares F from 22 to 30 and reads the first F columns. The loader rejects F outside that
range and any node on a feature past F.

`RIPWIRE_STAGE2_FEATURES` writes schema `ripwire.stage2_features/v2` (the 22 columns, then the 8). `--explain-model` lists the
compiled table's own F names. Later in the same release a 31st column, `title_cover`, was added: the dump is now
`ripwire.stage2_features/v3`, the loader accepts F from 22 to 31, and the compiled table reads all 31 (see
`changelog.d/stage2-learned-default-on.md`).

The compiled table is unchanged: it reads 22 columns, and the default and `RIPWIRE_STAGE2=0` answers are byte-identical to the
previous binary (102 of 102 outputs over 17 repositories × {default, stage 2 off} × {bundle, candidates, explain-rank}). No
measured latency cost: the cold `--for` median is −0.04 s on envoy and −0.06 s on vscode, which is noise.

Gate: `test/forstage2check.sh` arm L4 (dump v2, 35 columns), arm L6 (F = 30 accepted; F = 31, F = 21 and a node past F refused) and
arm S (the 8 columns pinned on a JS + C fixture).
