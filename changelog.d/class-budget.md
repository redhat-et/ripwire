### Changed — a `--for` page 1 that answers a lookup is capped at 7,000 B

Page 1 of a paged default `--for` answer was capped at the page it served without a cap (SIZE-PAGE), a median of about 14 KB. Now
(CLASS-BUDGET, `src/forpagebudgetswitch.h`, `src/lookupgate.h`, `src/forpages.h`, `src/verbs_for.h`) the cap is set by the question.
A terminal lookup about a subject the question names — where a name is defined, who calls it, where a quoted text is raised, what is
never called — gets 7,000 B (dev-130, fired and graded: every item kept, page-1 bytes -50.8 %). Every other question keeps the
SIZE-PAGE cap: an exploratory cap (10,000 or 11,000 B) still moved graded items off page 1, so exploratory questions are not capped yet. The class is read from the question's words alone
(`src/lookupgate.h` `lookupClass`: the where-defined cue rule plus the question's subject), so each next= page re-derives it. The
cap counts every byte page 1 serves: root, rows (as lines), legend and the question-sites block. `budget_bytes=` states it.

A page over its cap degrades in a fixed order, each step only while it is still over: the core legend becomes the pointer to the
full legend (`--legend=last`), the bodies become pointer rows (`--bodies=pointer`'s form), then rows move from the end of page 1
to page 2. Before that cut, a who-calls question leads with its small callers block (one definition, at most 8 callers;
`src/foranswerfirst.h` `leadSmallSubjectCallers`), so the cut takes ranked rows and not the answer (dev-130 ld-cockroach-08 kept its
four callers). The report-only `subject=` attributes are added only while page 1 stays within its class cap. Page 1 never holds a row the uncapped page 1 did not, and every row it drops is on page 2 by the root's next=. A page that
fits its cap is the uncapped page. `RIPWIRE_CLASS_BUDGET=0` restores the SIZE-PAGE cap (byte for byte the answer before this
change). `RIPWIRE_PAGE_BUDGET=0` turns both off, and its measurement arms keep their meaning. `--version` names
`classbudget=on|off`. A spelled `--legend`, another `--page-bytes` size and MCP are unchanged. New gate `test/classbudgetcheck.sh`.
