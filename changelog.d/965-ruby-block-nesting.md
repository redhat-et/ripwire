### Fixed — a Ruby block deepens cognitive nesting (#965, thanks @rdxrahul12)

A Ruby `do … end` or `{ … }` block was not a nesting level, so `xs.each do |x| if … end end` scored like a flat `if`. A
block now deepens ccx and nest the way a lambda does. An arrow lambda `->(x) { }` is counted once, not once for the lambda
and again for its body block. cx does not change, because a block is no decision. Ruby ccx and nest move upward for
block-heavy methods. Gate: test/rubymetricscheck.sh.
