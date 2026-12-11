### Fixed — a doc comment above attributes or decorators is no longer lost (#1031)

Rust puts `/// doc` above `#[derive(..)]`, and TypeScript puts `/** doc */` above `@Component({ .. })`. The doc reader
stopped at the first line that was not a comment, so these docs were not shown and their words were not indexed: in
gpui-component 0.12.0 about 243 of 300 documented types lost their doc, and `--for "display a message to the user"` did
not find `Alert`. The reader now goes past the attribute and decorator lines (one or many, one line or several, a comment
between two attributes) to the comment above them. One rule (`src/decoratorrun.h`, in the language's
`LangFacts::decoratorForm`) serves every surface: the `<doc>` on `--for` and signature rows, LSP hover,
`--comment-coherence`, and the `--for` index. In the index, the doc field of such a definition runs
from the comment to the definition, so the attribute text is in it too. A line with code after the attribute
(`@Input() caption: string;`) is not an attribute, so a method below a decorated property does not take its doc.
`kParserVer` 384: a warm cache re-indexes once. Gate: test/doc1031check.sh.
