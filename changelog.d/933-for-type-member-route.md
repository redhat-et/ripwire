### Changed — a "what breaks" question that names a type and its method is answered for that method (#933)

``What breaks if I change the signature of the `Router` interface's `match` method?`` kept only its last backtick
span, so `--for` answered it with `--uses=match`: every `match` of the tree, twin classes included. The two spans are now
read as one name when the words between them join a type and its member ("`T`'s `m`", "`T` interface's `m` method",
"the `m` method of `T`"), `T` is a type of the index and `T.m` resolves. "Who calls" and transitive questions keep their
verb on `T.m`. "What breaks" asks `--uses=T.m`, and `--impact=T.m` where `--uses` has no answer: an interface method,
whose implementors only `--impact` names, or a method with no counted use. Every other question routes as before, and so do
`--qsubject=report` and `--no-verb-route`. Gate: `test/memberroutecheck.sh`.
