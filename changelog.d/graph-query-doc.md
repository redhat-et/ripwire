### Added — search a library by purpose: `--graph-query` `doc( SET, "RE" )` (#1032, thanks @muayyad-alsadi)

`doc( SET, "RE" )` keeps the symbols whose doc text matches the regex, ASCII case ignored:
`ripwire <library> --graph-query='doc(kind(all,cls),"title bar|navigation")'` lists the types documented as a title bar
or navigation, whatever they are named. The doc text is the doc comment every other answer shows, read past attribute
and decorator lines (`#[derive(..)]`, a multi-line `@Component({ .. })`, `[Serializable]`) by the same reader (#1031),
matched whole rather than capped, plus a Python docstring. A heading, key or column of a document has no doc text. A
refused regex, a match the engine abandons or cannot safely try, or an unreadable file fails the query by name. Gate:
test/graphquerydoccheck.sh.
