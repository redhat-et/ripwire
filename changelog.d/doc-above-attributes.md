### Fixed — a doc comment above attributes or decorators is no longer lost (#1031)

Rust puts `/// doc` above `#[derive(..)]`, and TypeScript puts `/** doc */` above `@Component({ .. })`. The doc reader
stopped at the first line that was not a comment, so these docs were not shown and their words were not indexed: in
gpui-component 0.12.0 about 243 of 300 documented types lost their doc, and `--for "display a message to the user"` did
not find `Alert`. The reader now goes past the attribute and decorator lines (one or many, one line or several, a comment
between two attributes) to the comment above them, in the languages whose grammar leaves those lines outside the
definition: Rust, TypeScript, JavaScript and Dart (`LangFacts::attributesAboveDef`). C, C++, C#, Java, Kotlin, Swift and PHP
output does not change. Every surface reads it: the `<doc>` on `--for` and signature rows, LSP hover, `--comment-coherence`,
and the `--for` index. The index takes the comment only: the attribute text is not doc text, so `#[derive(Clone)]` does not
make a type match "clone". What an attribute line is has one classifier, `src/decoratorrun.h`, which the thin-forwarder rule
of `--quality-delta` now reads too; there, a C# `[HttpGet] // note` line is now a marker. An attribute over several
lines is read as code: a blank line in it, or a bracket in a string, a template string or a comment, does not end it. A
line with code after the attribute (`@Input() caption: string;`) is a property, so a method below it does not take its doc. `--comment-coherence`
counts a function whose attribute lines pass the scan limit (64 lines, 512 bytes a line) in `decorator_cut=`, not
`no_comment=`. `kParserVer` 396: a warm cache re-indexes once. Gate: test/doc1031check.sh.
