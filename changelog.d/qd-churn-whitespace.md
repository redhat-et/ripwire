### Fixed — `--quality-delta` short-horizon-churn no longer counts a re-indent as a rewrite where whitespace carries no meaning

The kind gates on two or more committed in-window rewrites of the lines a change edits, read from `git blame` on HEAD. A
plain blame credits a re-indented line to the re-indent commit, so a formatter pass could make a row gate (one real
rewrite plus a re-indent read as two) or stop one from gating (two real writes hidden behind one re-indent). The blame
now ignores whitespace (`-w`) for C, C++, Objective-C, Java, C#, Go, Rust, Swift, TypeScript, JavaScript, PHP, Kotlin,
Dart, Lua, Ruby, Elixir, Clojure, JSON and Protobuf files. Python, GDScript, YAML, Markdown, Bash, TOML and every
unclassified path (a Makefile, Haskell) keep plain blame, because there a re-indent can move code between blocks. `-w`
also ignores whitespace inside a line, string literals included. It is the same one git process per hunk. Not changed:
the per-file window count (`now=`), `--hotspots` churn and `--rank-by=churn` still count a whitespace-only commit.
Vendored paths (`vendor/`, `third_party/`, `node_modules/`) were never counted, because the crawl does not index them.
Gate: test/qchurnwhitespacecheck.sh.
