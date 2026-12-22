// svcheck fixture: a .vh header — a macro (never a symbol) and a free function at file scope ($unit).
`define SV_WIDTH 8
function automatic int twice(int v);
  return 2 * v;
endfunction
