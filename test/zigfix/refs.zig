const fs = @import("FS.zig");
const parser = @import("Parser.zig");

const Type = struct {
    pub fn f() void {}
};

const Value = struct {
    pub fn method(self: @This()) void {
        _ = self;
    }
};

fn f() void {}
fn method() void {}

pub fn importProbe() void {
    fs.openFile();
}

pub fn caseImportProbe() void {
    parser.parseToken();
}

pub fn typeCallProbe() void {
    Type.f();
}

pub fn methodCallProbe(value: Value) void {
    value.method();
}

fn intCast() u8 { return 0; }
fn builtinInput() u16 { return 42; }

pub fn builtinProbe() u8 {
    return @intCast(builtinInput());
}
