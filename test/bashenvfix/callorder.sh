#!/bin/bash
# #1015 (reported by jflowers): a read inside a function whose every call comes after a top-level write.
co_direct() { : "${CO_DIRECT:?}"; }
CO_DIRECT=1
co_direct
co_inner() { : "${CO_CHAIN:?}"; }
co_outer() { co_inner; }
CO_CHAIN=1
co_outer
co_multi() { : "${CO_MULTI:?}"; }
CO_MULTI=1
co_multi
v=$(co_multi)
if co_multi; then :; fi
# Usage: co_doc -- a full-line comment naming the function is not a call
co_doc() { : "${CO_DOC:?}"; }
CO_DOC=1
co_doc
co_sub() { : "${CO_SUBCALL:?}"; }
( CO_SUBCALL=1; co_sub )
# Negatives: these reads stay requirements.
co_before() { : "${CO_BEFORE:?}"; }
co_before
CO_BEFORE=1
co_before
co_never() { : "${CO_NEVER:?}"; }
CO_NEVER=1
co_trap() { : "${CO_TRAP:?}"; }
trap co_trap ERR
CO_TRAP=1
co_trap
co_infn() { : "${CO_INFN:?}"; }
co_setter() { CO_INFN=1; }
co_setter
co_infn
co_subw() { : "${CO_SUBW:?}"; }
( CO_SUBW=1 )
co_subw
co_pass() { : "${CO_PASS:?}"; }
CO_PASS="${CO_PASS:-}"
co_pass
co_redef() { : "${CO_REDEF:?}"; }
co_redef() { : "${CO_REDEF:?}"; }
CO_REDEF=1
co_redef
co_host() { co_nest() { : "${CO_NEST:?}"; }; co_nest; }
CO_NEST=1
co_host
co_recur() { : "${CO_RECUR:?}"; co_recur; }
CO_RECUR=1
co_recur
co_str() { : "${CO_STR:?}"; }
handler=co_str
: "$handler"
CO_STR=1
co_str
co_prefix() { : "${CO_PREFIX:?}"; }
CO_PREFIX=1 co_prefix
co_uncalled_caller() { co_via; }
co_via() { : "${CO_VIA:?}"; }
CO_VIA=1
co_via
co_procsub() { : "${CO_PROCSUB:?}"; }
cat <(CO_PROCSUB=1)
co_procsub
cat <(CO_PLAIN=1) >(CO_PLAIN=2)
: "${CO_PLAIN:?}"
