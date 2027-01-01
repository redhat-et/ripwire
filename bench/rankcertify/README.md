# How far down the PageRank order is provably right (#147): the measurement

The power iteration stops when two steps differ by less than `tolerance`, so the ranks it returns are close to the fixed point but are
not the fixed point. Two rows whose scores are very near could stand in the other order there. This file answers one question before
any attribute is designed: **for how many rows does the stop prove that the order is the fixed point's order?** It proposes no name and
no absence rule.

## The answer

- With the bound the stopping rule gives (one number for the whole vector), the certified prefix is **3 to 28 rows**, against 175 to
  200 rows shown and a top-K of 200. It never covers the shown list, on small trees no more than on large ones.
- Using the real last residual in place of `tolerance` changes nothing: `N` is the same on every corpus. The loop stops at the first
  residual under the tolerance, so the residual is always just under it (8.7e-07 to 9.8e-07).
- The bound is loose because it spends the error of the whole vector on one pair. A bound **per row**, from the same last two iterates,
  puts 87% to 99% of the first 200 rows above everything under them, and on nine of the ten corpora the prefix then runs to the **first
  exact tie**. On llvm-project it stops at row 9: rows 10 and 11 are 3.7e-07 apart and each can be off by 2.4e-07.
- So on these corpora exact ties decide `N`, not convergence. Two rows with the same score are ordered by id, and no bound can
  certify that.
- The **set** of the top 200 is certified by the row bound on every corpus, and by the vector bound on none.

## The bounds

Each iteration is `T(x) = a·M·x + (1 - a)·p`. `p` is the teleport vector and `M` is the in-edge matrix divided by `wOutDeg`, with the
columns of nodes without out-edges replaced by `p`. `a` is what the loop receives, `double( 0.85f )` = 0.850000023841857910. `M` has no
negative entry and its columns sum to 1, so `T` shrinks L1 distances by `a`. `x*` is the fixed point of this operator, built from the
float edge weights the graph stores. It is not the fixed point of some ideal weights.

With `x` the returned iterate, `d` its difference from the one before, `r = |d|` in L1 and `e = x - x*`:

| name | bound | used for |
| --- | --- | --- |
| B(tau) | `\|e\| < a/(1-a) · tolerance` = 5.667e-06 | any two rows |
| B(r) | `\|e\| <= a/(1-a) · (r + roundoff of r) + (roundoff of one step)/(1-a)` | any two rows |
| row bound | `\|e_i\| <= sum over m >= 1 of (a·M)^m \|d\|` at row i, plus the same roundoff | row i |

For B, rows i and j are in the right order when `s_i - s_j > B`, since `|e_i| + |e_j| <= |e|`. That holds for every row under j too, so
testing neighbours is enough. The row bound is different per row, so a row counts only when its lowest possible value is above the
highest possible value of **every** row under it.

What had to be padded, and how large it is:

| source | how it is bounded | size |
| --- | --- | --- |
| roundoff of one step | `d_in + 5` roundings on a target's own sum, one block plus one fold per block on its teleport share, times 2^-53 | 1.2e-13 to 2.9e-13 |
| roundoff of the residual sum | the same fold depth times r | under 1e-18 |
| column sums that are not 1 | summed in `long double` over `wOutDeg`: exactly 1 on every corpus. The weights are floats, so a double adds them up without an error | 0 |
| mass of `p` | the largest of 1, the column sums and the mass of `p` replaces 1 in the contraction factor | 1.7e-11 at most |
| narrowing to float before the sort | half an ulp on both scores, and the order tested is the order of the floats, ties by id | 2^-24 of the score |

The instrument also iterates on to the fixed point (L1 step under 1e-16) and checks the bounds against it. The real L1 error was never
above B(r), and no row was ever past its row bound.

## Numbers

Default map, `--no-cache --page-bytes=0` (the whole map, not its first page), `main` at `20d77f9b1`, top-K 200. `N` is counted
on the order of the kernel: every row of the graph, by float score, ties by id, before the map drops rows or buckets them by file.
`shown` is the number of ranked `<s>` rows in the map, under 200 where overloads are merged into one row (`overloads=`).

| corpus | rows | edges | iterations | r | N, B(tau) | N, B(r) | N, row bound | first exact tie | shown | top-K |
| --- | --: | --: | --: | --: | --: | --: | --: | --: | --: | --: |
| typeorm `a68efba` | 12,940 | 19,235 | 18 | 8.748e-07 | 28 | 28 | 80 | 81 | 200 | 200 |
| jj `1f55a28c0` | 13,449 | 33,194 | 54 | 9.631e-07 | 7 | 7 | 36 | 37 | 198 | 200 |
| etcd `ebc7944` | 14,407 | 32,807 | 50 | 8.915e-07 | 6 | 6 | 68 | 69 | 200 | 200 |
| ballista `2f808ea2` | 17,141 | 17,197 | 48 | 9.022e-07 | 10 | 10 | 116 | 117 | 200 | 200 |
| prometheus `cd2d6af` | 24,457 | 71,330 | 53 | 9.765e-07 | 19 | 19 | 20 | 21 | 200 | 200 |
| datafusion `e0a9ab0c9` | 58,162 | 145,624 | 54 | 9.028e-07 | 8 | 8 | 23 | 24 | 197 | 200 |
| ripwire `20d77f9b1` | 62,662 | 64,915 | 37 | 9.323e-07 | 11 | 11 | 11 | 12 | 183 | 200 |
| deno `ed7dcb8f` | 99,692 | 82,124 | 54 | 9.491e-07 | 6 | 6 | 21 | 22 | 198 | 200 |
| biome `beab8310bd` | 156,235 | 1,018,992 | 49 | 9.403e-07 | 8 | 8 | 112 | 113 | 199 | 200 |
| llvm-project `084a05921` | 1,463,719 | 4,332,949 | 47 | 8.806e-07 | 3 | 3 | 9 | 19 | 175 | 200 |

`first exact tie` is the first row whose score equals the next row's.

Over the first 200 rows of the same order, before any merging:

| corpus | above all below, B(r) | above all below, row bound | tied with the next row | neither | top-200 set, B(r) | top-200 set, row bound |
| --- | --: | --: | --: | --: | --- | --- |
| typeorm | 95 | 198 | 2 | 0 | no | yes |
| jj | 85 | 198 | 2 | 0 | no | yes |
| etcd | 68 | 196 | 2 | 2 | no | yes |
| ballista | 58 | 196 | 3 | 1 | no | yes |
| prometheus | 51 | 190 | 10 | 0 | no | yes |
| datafusion | 62 | 194 | 5 | 1 | no | yes |
| ripwire | 62 | 191 | 9 | 0 | no | yes |
| deno | 44 | 192 | 8 | 0 | no | yes |
| biome | 89 | 198 | 2 | 0 | no | yes |
| llvm-project | 27 | 174 | 25 | 1 | no | yes |

How loose the vector bound is:

| corpus | B(r) | real L1 error | largest error of one row |
| --- | --: | --: | --: |
| typeorm | 4.957e-06 | 3.61e-07 | 2.6e-08 |
| jj | 5.457e-06 | 5.32e-06 | 2.5e-07 |
| etcd | 5.052e-06 | 4.89e-06 | 5.5e-07 |
| ballista | 5.113e-06 | 5.07e-06 | 2.5e-07 |
| prometheus | 5.533e-06 | 5.22e-06 | 6.5e-07 |
| datafusion | 5.116e-06 | 4.77e-06 | 4.0e-07 |
| ripwire | 5.283e-06 | 5.21e-06 | 3.7e-07 |
| deno | 5.378e-06 | 4.88e-06 | 1.1e-07 |
| biome | 5.328e-06 | 5.17e-06 | 3.5e-07 |
| llvm-project | 4.990e-06 | 4.80e-06 | 2.4e-07 |

The vector bound is close to the real L1 error. It is the step from the vector to a pair that loses: the largest error of any one row is
8 to 191 times smaller than B(r).

## What it means for the design

- An attribute on B alone would be on every document, with an `N` under 30.
- The row bound is not free. Its sum was run to a tail under 1e-14, which took 113 or 114 more sparse products here, against 18 to 54 for
  the ranking. An earlier stop adds its tail to the slack. That trade was not measured.
- An exact tie needs a decision of its own. "Certified through row N" stops at it, although the rows after it are mostly as certain as
  the rows before it.

## Limits

- One rank vector per corpus, the default map's. `--map-diff` and the other priors move `p` and were not run.
- Kernel rows include rows the map never prints, so `N` is not a count of printed rows.
- `--rank-by=rrf`, HITS and lexical orders are not covered by any of this.

## Reproduce

`dump.patch` adds the instrument to `src/pagerank.cpp`. It is never built into the product and changes no output: the map was compared
with `main`'s on all ten corpora and is the same bytes.

```bash
git apply bench/rankcertify/dump.patch && cmake --build build --target ripwire
RIPWIRE_PR_DUMP=/tmp/rank build/ripwire CORPUS --no-cache --page-bytes=0 > /tmp/map.xml
python3 -I bench/rankcertify/prefix.py NAME /tmp/map.xml /tmp/rank.0
git checkout src/pagerank.cpp
```
