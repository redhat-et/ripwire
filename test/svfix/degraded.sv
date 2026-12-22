// svcheck fixture: a syntax error, then a module that must still extract.
module broken (input logic a;
  assign = ;
endmodule

module after_broken;
endmodule
