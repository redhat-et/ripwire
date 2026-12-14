### Fixed — JavaScript/TypeScript generator function expressions are indexed (#730, thanks @shivam512262)

`const f = function* () {}` and `const g = async function* () {}` now produce a definition row for `f` and `g`, so `--defs`, `--for` and `--callers` can resolve them. The change is limited to `variable_declarator` values in the JavaScript, TypeScript and TSX tag queries; generator function declarations already worked. It does not cover generator expressions assigned to object-literal properties, class fields, or CommonJS/prototype assignments.

Measured with `test/genexprcheck.sh`: before the query change the map lacks `f` and `g` and `--defs=f` finds nothing; after it, each corpus has one definition for both names and the four existing forms (`aFnExpr`, `asyncArrow`, `genDecl`, `asyncGenDecl`) are unchanged.
