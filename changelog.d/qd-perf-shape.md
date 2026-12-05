### Added — `--quality-delta` has a fifteenth kind, `perf-shape`: a hint row for a new call to a deprecated in-repo symbol

`perf-shape` reports a shape the change added inside a symbol it wrote. It is a hint: a row in a symbol that existed is
`sev="minor"`, a row in a new symbol is `origin="new-symbol"`, and neither gates. `rule=` names the shape. The first rule is
`deprecated-call`: the symbol calls more in-repo names whose definitions are marked deprecated than it did at the baseline.
The marker is read from the definition's own signature and the attribute, annotation, decorator or doc-comment lines directly
above it: `[[deprecated]]`, `__attribute__((deprecated))`, `__declspec(deprecated)`, `@Deprecated`, `@deprecated`,
`#[deprecated]`, `[Obsolete]`, `@available(*, deprecated)`, Go's `// Deprecated:`, and for Python also a
`warnings.warn(..., DeprecationWarning)` statement at the body's own indentation. `was=`/`now=` count distinct names and
`why=` lists the names called now.

The row count is a floor. A callee is matched by name, so a name that also has an unmarked definition is skipped. A marker on
a prototype whose indexed definition is unmarked is not seen. A caller that is itself marked deprecated makes no row. Marking a
callee deprecated does not flag callers the change did not rewrite.

The baseline snapshot gained one map (the per-symbol counts), so the snapshot cache scheme moved 46 -> 47 and a cached v46
blob is rebuilt on first use. Every other kind's rows are unchanged. Gate: `test/qdperfshapecheck.sh`.
