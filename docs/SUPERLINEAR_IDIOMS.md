# Super-linear idioms, per language

The `super-linear` kind of `--quality-delta` (the fourteenth; report-only) names work a loop repeats over a container that
can grow. This page lists, per language, what the kind reads as a scan, what it reads as a bound, and what it never claims.
The tables live in `src/looplang_<lang>.h`; the generic reader is `src/loopfacts.h`; the order arithmetic is `src/order.h`.
`--help` (`--quality-delta`, `--quality-off=`) is the authority on flags.

## How a row is computed (every language)

A site's order is N^k. k is the operation's own cost (1 for a scan, a count or an inner loop; log N is added for a sort)
plus one for each enclosing loop that scales and whose trip does not hand the operation a fresh piece:

- a loop over the operation's own item (`for( line : lines ) line.find( x )`) does not multiply: the trips scan different
  pieces, so the total is the sum of the pieces;
- a CSR or item-of pair (`for( e = off[u]; e < off[u + 1]; ++e )`, `for( v : g.out[next[i]] )`) counts once;
- a loop over a named constant, a literal list or an initializer list does not scale;
- a loop stopped at a named constant (`i < kMax`, `std::min( n, kCap )`, a `break` or `return` at a limit, a cut prefix such as
  `substr( 0, k )`) does not scale;
- a walk that starts at a binary search (in the head or in a local it starts from) and stops when the key changes visits one
  key's run; a cursor carried from an enclosing loop, or declared outside every enclosing loop and only moved forward (a merge
  walk), totals one pass;
- a loop under `if( X.empty() )` that fills X runs once (a lazy fill);
- an operation in a `return`, or followed by `break` / `return`, runs once.

k >= 2 is a row. One sort (N log N) is never a row. `why=` spells the order (`N^2`, `N^2 log N`, `N^3`, `N^3 log N`, `N^4+`),
the containers outer to inner (`(grows in the loop)` when the loop appends to it), what repeats, and the tier: T1 when every
container is a member or one the loop grows, T2 otherwise. A site whose every container is a parameter is T3 and is held in
stage 1: its size is the caller's, so it is computed and never printed.

## C and C++ (`src/looplang_cpp.h`, report-only)

| Reads as a scan (N) | Reads as cheap |
| --- | --- |
| `std::find` / `find_if` / `count` / `any_of` / `search` / `min_element` … and their `ranges::` forms over a sequence | `find` / `count` / `contains` / `at` on a hash container (O(1)) |
| `find` / `rfind` / `find_first_of` … / `contains` on a `vector`, `string`, `string_view`, `span`, `array`, `deque` | the same on `map` / `set` / `btree_map` (log N, counted 0) |
| `erase( begin )`, `insert( begin, … )`, `pop_front` on a vector; `erase( 0, n )` on a string | `std::lower_bound` / `upper_bound` / `binary_search` (log N) |
| `std::remove` / `erase` / `unique` / `reverse` / `fill` / `rotate` (a whole pass) | `std::distance` (O(1) on random access; declined) |
| `std::sort` / `stable_sort` / `.sort()` (N log N) | `operator=` and a project's own `concat` (stage 2 reads bodies) |
| `strlen`, `strchr`, `strstr`, `memchr`, `strcat`, `strcspn`, `strspn` | |
| an inner `for` / `while` over a container, and a callback algorithm with a lambda (`for_each`, `transform`, …) | |

Typing: a container's class comes from the nearest local declaration, a parameter, or a field of a type defined in the
same file. An untyped receiver gives no class-conditioned row: it is never guessed (stage 1 does not yet print how many
sites that skipped, nor how many T3 sites it held).

An operation in a loop's own condition (`for( i = 0; i < strlen( s ); ++i )`) is not read yet: stage 1 reads the
operations of a loop body. A fixed-size array (`char s[256]`) is bounded by its size and prints no row.

## Python, TypeScript / JavaScript, Rust

Their tables exist with `status` Off: the reader's fenced regions for indentation blocks and the brace lexer are filled by
the per-language lanes, which ship a table ON only when it meets the bar on that language's fixtures and trees.

## What no stage-1 row claims

- a measured cost: a container that stays small keeps a row cheap; the row is a question, not a verdict;
- the loop in a caller, a callee's own cost, the reach of a guarded entry (stage 2);
- a fix: stage 1 prints no `fix=` text, because the right one depends on facts it does not read (a find whose result is
  dereferenced is a lookup, not a membership test; a count compared with 1 is a multiplicity; a second scan keyed on the first
  match's field needs two side tables; a running counter needs a proven order).

Turn the kind off with `--quality-off=super-linear`, or one language's table with `--quality-off=super-linear:<lang>`
(`cpp`, `c`, `py`, `ts`, `js`, `rs`); any other name is refused. `RIPWIRE_QUALITY_OFF` takes the same list.
