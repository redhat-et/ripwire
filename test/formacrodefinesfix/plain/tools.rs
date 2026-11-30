// A registrar macro that mints the tool table every caller reads.
macro_rules! tools {
    ($($tool:ty),* $(,)?) => {
        pub const ALL_TOOL_NAMES: &[&str] = &[ $(<$tool>::NAME,)* ];
        pub fn tool_supports_provider(name: &str) -> bool {
            ALL_TOOL_NAMES.contains(&name)
        }
        pub struct ToolTable;
    };
}

tools!(ReadTool, WriteTool);

pub fn load_tools() -> &'static [&'static str] {
    tool_supports_provider("read");
    ALL_TOOL_NAMES
}
