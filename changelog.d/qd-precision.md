### Fixed — `--quality-delta` stops counting docstrings as code and stops gating on decorated thin-forwarder families

Two misfires from one agent session (adding a parameter to one `@mcp.tool()` function). First, the verbosity kind counted a
Python docstring as code, so a row at bar 60 pushed the agent to cut the docstring. Docstrings are now left out like comments:
Python docstrings (a nested def's too), Ruby `=begin`/`=end`, Lua `--[[ ]]`, Elixir `@moduledoc`/`@doc`/`@typedoc` heredocs,
Clojure docstrings and `;` comments. The C family's `///`, `//!` and `/** */` already counted as comments, and a test now pins
22 languages and file types (CUDA and Metal included). Second, six gating duplication rows paired the tool with its sibling
forwarders. When every member of a group carries a decorator, annotation, attribute or registration macro, its body is one or
two statements that only pass arguments to functions the repository defines, and no member's callees are a subset of
another's, the group is reported minor with `why="thin forwarders, different targets"`. The row still prints. Measured on
50 commit ranges of four repositories (ripwire, fmt, hono, textual) against the previous binary: all 178 clone rows are kept
unchanged (none lost, none demoted) and exit codes are identical. Only textual has Python verbosity rows: 111 change value, 20
fall under the bar and leave the report, and gating verbosity rows go from 22 to 18 (7 stop gating and 3 start; each flip
follows the code-line count once docstrings are left out). On the reproduction fixture (code-review-graph, one parameter added
to an `@mcp.tool()` function) gating goes from 7 rows to 0. Gate: test/qdprecisioncheck.sh.
