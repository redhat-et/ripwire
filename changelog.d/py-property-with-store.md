### Fixed — Python: a `with ... as self.p` target is not a getter call

Python: `with ctx() as self.p:` no longer reads as a call of the `p` property's getter in `--callers` / `--callees` / `--impact`. The statement runs the setter.
