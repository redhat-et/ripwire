pub fn wordJoins(a: bool, b: bool) i32 {
    if (a and b or a) {
        return 1;
    }
    return 0;
}

pub fn noJoins(a: bool) i32 {
    if (a) {
        return 1;
    }
    return 0;
}
