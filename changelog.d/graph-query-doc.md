### Added — search a library by purpose: `--graph-query` `doc( SET, "RE" )`

`doc( SET, "RE" )` keeps the symbols whose doc text matches the regex, ASCII case ignored:
`ripwire <library> --graph-query='doc(kind(all,cls),"title bar|navigation")'` lists the types documented as a title bar
or navigation, whatever they are named. The doc text is the comment right above the definition, read past attribute and
decorator lines (`#[derive(..)]`, a multi-line `@Component({ .. })`, `[Serializable]`), plus a Python docstring. Only
doc() reads past attributes; every other answer is unchanged (redhat-et/ripwire#1031 stays open for them). A refused
regex or an unreadable file fails the query by name. Gate: test/graphquerydoccheck.sh.
