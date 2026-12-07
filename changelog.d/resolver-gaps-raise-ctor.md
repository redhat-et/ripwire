### Fixed — A bare `raise Cls` is a construction call

`raise SomeError` (no parentheses) constructs `SomeError` just as
`raise SomeError()` does, so `--callers=SomeError` and `--impact` now list the raising function. The site is
recorded only where the file binds the name at module scope, through a class definition or an import (for
`raise mod.SomeError`, `mod` must be an import). It is not recorded when an enclosing function rebinds the name
(a parameter, an assignment, or `except E as name`), so `raise err` with an exception instance makes no edge.
Parser version 376. Gate: `test/raisectorcheck.sh`.
(Measured: zulip's 2 resolver-gap census items fixed, `api_jira_webhook` and `api_statuspage_webhook`; the
30 sampled sites all bind the right class; `--callers` page-1 bytes +2.1 % on zulip, 0 on the other five repos.)
