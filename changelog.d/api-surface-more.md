### Fixed — `--quality-delta`'s api-surface kind reads Ruby, PHP, Lua, Elixir, Dart, GDScript and Clojure too

The api-surface kind now reads every code language this build parses but Protobuf, whose wire contract is field numbers and types rather than a definition's visibility or parameter count; a changed Protobuf definition stays named in `api-unread=`.

The same one decision reads seven more rows of the language table: Ruby is public unless `private` or `protected` stands on the method's line or on a line of its own above it in its class (a `public` line reopens), PHP unless `private`, Lua unless `local`, Elixir `def` and `defmacro` (not `defp`, `defmacrop` or `defguardp`), Dart and GDScript unless the name starts with `_`, and Clojure `defn` (not `defn-`). Every row in these languages is `sev="minor"` until each language's precision is measured; no local history in them was available to measure, so only the gate's fixtures back these rules. The report-only legend now names the gating set (C/C++/Objective-C with CUDA and Metal, TypeScript/JavaScript, C#) instead of listing the others.

Not read, and stated: a Ruby `private :name` call, and a section line inside a nested class (it also closes the outer class's later members).

The quality snapshot scheme moves to 45, so an older snapshot cache is rebuilt once. Gate: `test/apisurfacelangcheck.sh`.
