// svcheck fixture: an ANSI module, a task inside it, and a top that instantiates it twice and calls through a package.
module leaf #(parameter int W = 8) (input logic a, output logic b);
  assign b = my_pkg::add1(a);
  task automatic poke();
    $display("poke");
  endtask
endmodule

module top (input logic clk);
  logic x, y;
  my_pkg::Base obj;
  bus_if u_bus (.clk(clk));
  leaf #(.W(4)) u_leaf (.a(x), .b(y));
  leaf u2 (x, y), u3 (y, x);
  initial begin
    obj = new();
    obj.run();
    obj.ext_m(3);
    u_leaf.poke();
  end
endmodule
