### Fixed — a JavaScript/TypeScript call by a literal key reaches the method it names (#375, thanks @thebrownhuman)

`s["onLoad"]()` is the same call as `s.onLoad()`, but the three `tags.scm` files captured only the dotted form, so the quoted one
was no call at all: `--callers=onLoad` and `--uses=onLoad` never named its function, and no census bucket held the site. It is now
captured, and its receiver is read from the object in front of the bracket by the rule the dotted call uses, so both spellings get
the same answer and there is no new tier. The deprecated-call row of `--quality-delta` reads the receiver in front of the bracket
too. Left as they were: a computed key (`s[k]()`), a template with a hole, a key that is no identifier
(`api["tasks:canDelete"]()`) and a read without a call. Python and Go are not covered yet. Gate: `test/jsliteralcallcheck.sh`.
