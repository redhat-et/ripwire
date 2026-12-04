### Fixed — two complexity-walk scans grow with the form's width, not its square

Two per-node scans that the Clojure control forms and CX-PARITY added to the complexity walk did quadratic work on one
wide form. A Clojure control head (`if`, `when`, `and`, …) asks every enclosing `let`/`loop`/`for`/fn scope whether a
local shadows it, and each ask rescanned the scope's whole binding vector: a `let` of N bindings with N control forms
visited about N² binding slots (181,500 at N=300 and 723,000 at N=600, counted, on the pre-change code). A scope's answer
for one name is now taken once per function and read by every later head (605 and 1,205 slots on the same two files).
A Java `switch` arm's leading labels, and every "does this node carry this anonymous keyword" read (C-family `default`,
C# `case`/`default`/`break`, Kotlin `else`), were indexed child loops, which restart from the first child on each call;
both are one cursor pass now. cx, ccx and nest are unchanged: `--metrics` output is byte-identical before and after on
the generated fixtures and on the Clojure, Java, C# and C trees it was compared on. The counts are work counters
(`RIPWIRE_STATS=1`, the `[mem] cx_scan` line), not timings; no speed figure is claimed. Gate: test/cxscanscalecheck.sh.
