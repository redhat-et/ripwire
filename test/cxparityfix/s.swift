func sw(x: Int) -> Int {
    var r = 0
    switch x {
    case 1: r = 10
    case 2: r = 20
    case 3: r = 30
    default: r = 0
    }
    return r
}

func bo(a: Bool, b: Bool, c: Bool) -> Int {
    if a && b || c { return 1 }
    return 0
}

func te(a: Bool) -> Int {
    return a ? 1 : 2
}

func nl(xs: [Int], ys: [Int]) -> Int {
    var n = 0
    for i in xs {
        for j in ys {
            if i == j { n += 1 }
        }
    }
    return n
}

func t2(f: () throws -> Void, g: () -> Void) {
    do { try f() } catch let e as DecodingError { _ = e; g() } catch { g() }
}

func nc(a: Int?, b: Int) -> Int {
    return a ?? b
}

func tc(f: () throws -> Void, g: () -> Void) {
    do { try f() } catch { g() }
}
