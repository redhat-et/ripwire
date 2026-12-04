### Fixed — Java enhanced `for` loops count in cx, ccx, nest and ev (#993, thanks @inverteum)

A Java `for (T x : xs)` loop (tree-sitter's `enhanced_for_statement`) was no decision, no nesting level and no ev loop, so
a method built on enhanced-for loops scored as if it had no loops. It now counts as a classic `for` does. Java cx, ccx,
nest and ev move upward for such methods. Gates: test/metricscheck.sh, test/essentialcxcheck.sh (enhancedBreak).
