// svcheck fixture: Verilog-2005, a non-ANSI header, a function and a task, and a positional instantiation.
module legacy_top (clk, q);
  input clk;
  output q;
  reg q;
  wire w;

  function parity;
    input [7:0] d;
    parity = ^d;
  endfunction

  task reset_q;
    q = 1'b0;
  endtask

  leaf u_old (clk, w);

  always @(posedge clk) q <= parity(8'h0f);
endmodule
