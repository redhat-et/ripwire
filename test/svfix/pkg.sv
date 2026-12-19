// svcheck fixture: a package with a free function, a class with methods, an out-of-body method and an interface class.
package my_pkg;
  typedef logic [3:0] nib_t;

  function automatic int add1(int x);
    return x + 1;
  endfunction

  interface class Runner;
    pure virtual task run();
  endclass

  class Base implements Runner;
    int v;
    function new();
      v = 0;
    endfunction
    virtual task run();
      $display("run %0d", add1(v));
    endtask
    extern function void ext_m(int a);
  endclass

  function void Base::ext_m(int a);
    v = add1(a);
  endfunction
endpackage
