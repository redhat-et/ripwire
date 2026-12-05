fn sw(x: i32) -> i32 {
    let r;
    match x {
        1 => r = 10,
        2 => r = 20,
        3 => r = 30,
        _ => r = 0,
    }
    r
}

fn bo(a: bool, b: bool, c: bool) -> i32 {
    if a && b || c { return 1; }
    0
}

fn nl(xs: &[i32], ys: &[i32]) -> i32 {
    let mut n = 0;
    for i in xs {
        for j in ys {
            if i == j { n += 1; }
        }
    }
    n
}
