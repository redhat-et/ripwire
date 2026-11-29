// A brace inside a string literal or a comment must not shift the transcriber's depth.
macro_rules! tools {
    () => {
        pub const OPENER: &str = "a lone { in a string";
        // a lone } in a line comment
        /* and a lone { in a block comment */
        pub const CLOSER: &str = "a lone } in a string";
        pub fn after_the_braces() -> usize { 0 }
    };
}

tools!();

pub fn load_tools() -> usize {
    let _ = OPENER;
    let _ = CLOSER;
    after_the_braces()
}
