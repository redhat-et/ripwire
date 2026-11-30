### Fixed — `--edit-check` reads a C++ default that spells a template argument list, and a `...` that is not the list's tail; a cut `--pack-task` head says how many rows it prints

Three findings CodeRabbit left on #856, each red on the merged main first:

- `--edit-check` split `int take( int x, Pair<int, int> p = Pair<int, int>{} )` into three parameters, so the list read as `arity_unknown="1"` and no caller was checked. A default value's `<` after a name, closed by a balanced `>` that a template-id continues past (`{`, `(`, `::`, `,`, `)`), now holds its commas. A comparison (`bool b = 1 < 2`) still splits. A comma inside angles that hold any other byte (`IP<-1, 2>{}`) still splits, and the list stays `arity_unknown=`, disclosed.
- `--edit-check` counted any `...` in an entry as a variadic tail: a default `const char* s = "..."` (C++) or a callback type `cb func(...int)` (Go) made the list unbounded with a lowered minimum, so `fmt()` and `run( cb )` went unflagged. Only a `...` outside every nested bracket and before the default's `=` counts now. A pack declared inside its own declarator parentheses still counts (`T (&...rs)[2]`, `int (S::*...pm)()`, `int (*...cb)( T )`, CodeRabbit #891), while a function pointer's own C varargs (`void (*cb)( int, ... )`) does not.
- A `--pack-task` head cut below `total=` kept the cut's `shown=` after the fold printed fewer rows (`shown="31"` over 26 printed rows). It now says the rows it prints, the first 12 and one `<t>` per further file. A head that dropped no row keeps `shown=` equal to `total=`.

Gates: `test/editcheckaritycheck.sh` K9, K10 and K11 (with twins for the comparison stops), `test/packclasscheck.sh` (H) and (I).
