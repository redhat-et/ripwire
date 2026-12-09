export function outer() {
  function foo() { return 1; }
  function bar() { return 2; }
  return foo() + bar();
}
