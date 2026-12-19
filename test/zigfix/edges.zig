const // note before name
Commented = // note before struct
struct {
    pub fn commentedMethod() void {}
};

const annotationOnly: struct { x: i32 } = .{ .x = 1 };

pub fn @"a.b"() void {}
pub fn @"c.b"() void {}
pub fn @"x<y"() void {}

pub fn escapedCaller() void {
    @"a.b"();
}

fn commentedTestTarget() void {}

test // note before anonymous block
{
    commentedTestTarget();
}
