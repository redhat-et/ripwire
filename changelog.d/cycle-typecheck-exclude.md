### Fixed — `--quality-delta` new-cycle no longer flags a Python import under `if TYPE_CHECKING:` or in a function body (#995)

A Python import written under `if TYPE_CHECKING:` (or `typing.TYPE_CHECKING`), or inside a function or method body, does not
run when its module loads. That is the standard way to break an import cycle at runtime, so the coupling kind's new-cycle
facet no longer counts such an edge when it judges cycles. On textual, 16 of 42 new-cycle flags in the coupling backtest
were closed this way, and all 12 that were labeled were noise. An edge still counts if any one of its imports runs at module
level. A `try: … except ImportError:` import, a class-body import and a TypeScript `import type` still count. The root
reports `coupling_deferred_edges=N` when N such edges would have closed a new cycle. `--deps`, navigation and
co-change still list the edge, and their output is byte-identical.
