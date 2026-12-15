### Fixed — `--quality-delta` npos-wrap and unsigned-wrap read the guards in front of them more exactly

`--quality-delta` defect-shape: `unsigned-wrap` no longer reports `n-- > 0` / `n-- == 0` after an earlier
`if( n == 0 )` / `if( !n )` that returns, continues, breaks or throws in the same or an enclosing block, when
n is not written or aliased in between and the decrement runs once past the guard (no loop, lambda or local
class opened after it, no case label, preprocessor arm or goto in the way); it also reads a lambda head with
`mutable`, `noexcept`, an attribute or a trailing `-> T` when it scopes a counter. `npos-wrap` now compares
start positions: a test of `find( c, a )` no longer clears `find( c, b ) + K` or `rfind( c, a ) + K`.
