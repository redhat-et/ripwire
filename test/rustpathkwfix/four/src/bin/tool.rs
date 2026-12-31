// a src/bin/ target: a crate of its own
fn tool_helper() {}

fn tool_self_caller() { self::tool_helper(); }

fn tool_lib_caller() { crate::lib_only(); }
