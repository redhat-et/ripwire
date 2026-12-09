// The rule grammar, one finding each (CodeRabbit on #860):
//   a matcher's words are patterns, not items: `Phantom` is never listed;
//   Rust block comments nest: `inside_comment` sits inside the outer comment and is never listed;
//   a modifier is not the name: `static mut COUNTER` lists COUNTER, `const unsafe fn` lists unsafe_tool;
//   `macro_rules! inner` lists inner (the bang is declaration syntax), and `macro_rules! $name` lists nothing.
macro_rules! tools {
    (struct Phantom) => {
        /* outer /* inner */ pub fn inside_comment() {} */
        pub static mut COUNTER: u8 = 0;
        pub const unsafe fn unsafe_tool() -> usize { 0 }
        macro_rules! inner { () => {} }
        pub fn real_tool() -> usize { 0 }
    };
    ($name:ident) => {
        macro_rules! $name { () => {} }
    };
}

tools!(struct Phantom);

pub fn load_tools() -> usize {
    real_tool()
}
