### Changed — more one-subject lookups get the 7,000 B page, and a multi-part where-defined question keeps the ranked page

Three changes, one switch (`RIPWIRE_LOOKUP_WIDEN=0` restores the old answers byte for byte).

- **More lookups.** A `--for` question is now also a lookup (page 1 capped at 7,000 B) when it names exactly one code-shaped name and asks for its definition (`cmd_find_target definition`), its callers (`who launches reduce6`), what breaks if it changes (`impact of changing Region.intersection in geometry.py`), or is only the name (`status_message_set`). A question with two or more wh-words, a how/why/trace/flow word, an import form or an add request stays exploratory. Measured offline (EXPLORE-CAP stage 0, `src/lookupgate.h`): 10 dev rows move, with no Complete row lost and page-1 bytes going from 145,836 to 69,353. 9 of 106 real exploratory agent calls would move.
- **A how/why or multi-part where-defined question is not routed to `--defs`.** In 0.7.1 dev builds, "Where is `cudaParams` defined, what is its type and how do host values get into it?" was answered with only the `--defs` rows and `stop="exact: … Nothing more to find."`. Five dev questions and three held-out ones lost their other parts that way. They now get the ranked `--for` page (`src/forroute.h` `multiPartQuestion`). One correct stop page (cu-13) is given up.
- **A routed where-defined answer stops only on a one-part question.** `stop=` rides a routed `--defs` answer only when nothing but a scope follows the definition word (`src/verbs_forroute.h`). "Where is `X` defined?" keeps its stop page.

Gate: `test/lookupwidencheck.sh`.
