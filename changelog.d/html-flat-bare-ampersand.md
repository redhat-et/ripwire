### Fixed — an HTML page's whole-text reading keeps the words after a bare `&`

`extractHtmlFlat` (the text an HTML page's file node is ranked by in `--for`, `--query` and `--pack-task`) read any `&` followed
by a `;` within 8 bytes as an entity and replaced the whole span with one space, so `Tom & Jerry; fun` read as `Tom fun` and
`a && run();` lost `run()`. Only a name or a `#number` between the `&` and the `;` is an entity now, the rule `htmldoc.h`'s
`decodeEntity` already applied to the page's section text.
