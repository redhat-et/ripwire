### Fixed — Python property reads are getter calls

Reading `obj.p`, where `obj`'s class defines `@property def p`
(or `@cached_property`), runs that getter. `--callees`, `--callers` and `--impact` now list the getter at the read.
The edge is made only when a receiver rule proves the class (`self`, a typed parameter, a constructed local, or a
field the class assigns). Only the getter is bound, never its `@p.setter` twin or a same-named method elsewhere.
An assignment target, `del o.p` and a plain method read as a value make no edge. Parser version 374, so the first
run after upgrading re-parses. Gate: `test/propertyreadcheck.sh`.
(Measured on the L4 corpus: 4 of beets' resolver-gap census items fixed, for example `fix_art`; 30 of 30 sampled
sites correct; `--callers` page-1 bytes +0.42 % over the 182 sampled symbols, +1.6 % on beets.)
