const Left = struct {
    pub fn twinPut(self: @This()) void {
        _ = self;
    }
};

const Right = struct {
    pub fn twinPut(self: @This()) void {
        _ = self;
    }
};

pub fn twinCaller(l: Left, r: Right) void {
    l.twinPut();
    r.twinPut();
}
