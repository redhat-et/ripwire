; A defining list has a symbolic head followed by a symbolic declared name.
; ingest_clojure.h classifies the head and excludes quote/discard contexts.
;
; Every `[...]* .` below is preceded by its own `.`, and that leading anchor is load-bearing. tree-sitter
; v0.27 made an anchor that follows a quantified step which matched ZERO times vacuous unless the step
; itself is anchored (query.c, `skipped_quantifier`): `(list_lit [(comment)]* . value: X)` then matches
; EVERY symbolic child, so each argument of `(assoc m :c 3)` read as a call of `m`. Up to v0.26.9 the same
; text meant "first child after any comments". Anchored on both sides, the two cores agree
; (test/tscorebumpcheck.sh arm D pins the argument-is-not-a-call case).
(list_lit
  . [(comment) (dis_expr)]* .
  value: (sym_lit name: (sym_name))
  . [(comment) (dis_expr)]* .
  value: (sym_lit name: (sym_name) @name)) @definition.other

; Only symbolic list heads can be direct calls. Special forms and declaration
; heads are excluded by the Clojure capture filter.
(list_lit
  . [(comment) (dis_expr) (meta_lit)]* .
  value: (sym_lit name: (sym_name) @name)) @reference.call

; An anonymous function literal is a call of its head: `#(f %)` is `(fn* [x] (f x))`.
(anon_fn_lit
  . [(comment) (dis_expr) (meta_lit)]* .
  value: (sym_lit name: (sym_name) @name)) @reference.call
