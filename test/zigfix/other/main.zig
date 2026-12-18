const Other = struct {
    x: i32,

    pub fn distance(self: @This()) i32 {
        return self.x;
    }
};

pub fn main() void {
    otherOnly();
}

fn otherOnly() void {}
