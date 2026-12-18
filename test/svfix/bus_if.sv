// svcheck fixture: an interface with a modport and a function.
interface bus_if (input logic clk);
  logic req;
  modport m (output req);
  function automatic logic is_idle();
    return !req;
  endfunction
endinterface
