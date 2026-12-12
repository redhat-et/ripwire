// Items nested inside a minted item are that item's internals, not the macro's surface.
macro_rules! tools {
    () => {
        pub const ALL_TOOL_NAMES: &[&str] = &[ "read" ];
        const _: () = {
            const fn nested_str_eq(a: &str, b: &str) -> bool { a.len() == b.len() }
            const NESTED_NAMES: &[&str] = ALL_TOOL_NAMES;
            let _ = nested_str_eq("a", "b");
            let _ = NESTED_NAMES;
        };
        pub fn built_in_tools() -> usize {
            fn nested_helper() -> usize { 1 }
            nested_helper()
        }
    };
}

tools!();

pub fn load_tools() -> usize {
    let _ = ALL_TOOL_NAMES;
    built_in_tools()
}
