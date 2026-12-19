pub const Point = struct {
    x: i32,

    pub fn distance(self: @This()) i32 {
        return self.x;
    }
};

const Status = enum { ready, waiting };
const Reply = union(enum) { data: u32, failed: bool };
const Handle = opaque {
    pub fn dispose() void {}
};
const FileError = error{ Missing, PermissionDenied };

extern "c" fn readFile() c_int;
export fn exported() c_int { return 1; }
inline fn inlined() i32 { return 2; }

pub fn Box(comptime T: type) type {
    return struct {
        value: T,

        pub fn unwrap(self: @This()) T {
            return self.value;
        }
    };
}

fn fallible() FileError!i32 {
    return 1;
}

pub fn tryProbe() FileError!i32 {
    return try fallible();
}

pub fn catchProbe() i32 {
    return fallible() catch 0;
}

pub fn main() void {
    _ = inlined();
}

fn stringSubject() void {}
fn identifierSubject() void {}
fn anonymousSubject() void {}
fn untouched() void {}

test "reads a point" {
    stringSubject();
}

test identifierSubject {
    identifierSubject();
}

test {
    anonymousSubject();
}
