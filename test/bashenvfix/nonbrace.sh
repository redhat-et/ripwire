#!/bin/bash
# #1029: a function whose body is not a { … } group is tracked as a function; a `local`/`declare` in it is scoped to
# the body's closer. Plain assignments are still call-unaware (as in a { … } body), so they still hide later reads: #1082.
nb_if() if true; then NB_IF_SET=1; fi
: "${NB_IF_SET:?}"
nb_while() while false; do NB_WHILE_SET=1; done
: "${NB_WHILE_SET:?}"
nb_case() case x in x) NB_CASE_SET=1 ;; esac
: "${NB_CASE_SET:?}"
nb_until() until true; do NB_UNTIL_SET=1; done
: "${NB_UNTIL_SET:?}"
nb_for() for i in 1; do NB_FOR_SET=1; done
: "${NB_FOR_SET:?}"
# Nested non-brace bodies: the body is still the function's, and the outer closer is where a local write's scope ends.
nb_nested() if true; then while false; do NB_NESTED_SET=1; done; fi
: "${NB_NESTED_SET:?}"
# Negatives. A top-level write still hides the read; a read inside the body after its write is the script's.
NB_TOP_SET=1
: "${NB_TOP_SET:?}"
nb_inner() if true; then NB_INNER_SET=1; echo "$NB_INNER_SET"; fi
nb_req() if true; then : "${NB_REQ_IN:?}"; NB_REQ_IN=1; fi
# A local inside a non-brace body is function-scoped too; the read after the closer is the caller's.
nb_local() if true; then local NB_LOCAL_SET=1; fi
: "${NB_LOCAL_SET:?}"
# The issue's exact repro: the function is never called, but the call-unaware lexical rule still lets its plain write
# hide the read. #1082 flips this deliberately; pinned so the flip is loud.
nb_never() if true; then NB_NEVER_SET=1; fi
: "${NB_NEVER_SET:?}"
# The `function` keyword with a SPACED signature (#1083 review): the name's early return keeps command position on,
# so the signature `(` is the one head spelling that reaches the Command-paren branch — the marker must survive it.
function nb_kw_spaced () { local NB_KWSP_SET=1; }
: "${NB_KWSP_SET:?}"
# Control: the tight keyword spelling — the signature sits inside the word and is never a paren byte.
function nb_kw_tight() { local NB_KWT_SET=1; }
: "${NB_KWT_SET:?}"
# The spaced keyword signature must reach a non-brace body opener too, not just a `{`.
function nb_kw_if_spaced () if true; then local NB_KWIF_SET=1; fi
: "${NB_KWIF_SET:?}"
# The keyword spelling inside an enclosing subshell: the skipped signature `(` balances the enclosing paren count.
( function nb_kw_enclosed () { local NB_KWSUB_SET=1; } )
: "${NB_KWSUB_SET:?}"

# The composition (#1015 × #1029): the call-order rule follows a non-brace body now that the body is tracked.
# nb_called is called only after NB_CALLED_SET=1, so the required read inside its if/fi body is the script's own.
nb_called() if true; then : "${NB_CALLED_SET:?}"; fi
NB_CALLED_SET=1
nb_called
