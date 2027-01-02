// SWIFT-PARAMS fixture (test/swiftparamscheck.sh). The expected params= is written beside each def.

func labelsTwo(from a: Int, _ b: Int) -> Int { return a + b }                                   // 2: external + internal label = one each
func variadicOne(_ xs: Int...) -> Int { return xs.count }                                     // 1: a variadic
func inoutTwo(_ a: inout Int, by b: Int) { a += b }                                             // 2: inout
func defaultedThree(a: Int, b: Int = 1, c: String = "x") -> Int { return a + b + c.count }   // 3: two defaulted
func fnTypeOne(_ f: (Int, Int) -> Int) -> Int { return f(1, 2) }                               // 1: the function type's list is not the def's
func escapingTwo(_ a: Int, completion: @escaping (Int) -> Void) { completion(a) }              // 2: an attributed closure parameter
func genericTwo<T: Equatable>(_ a: T, _ b: T) -> Bool { return a == b }                         // 2: generic
func autoclosureTwo(_ cond: @autoclosure () -> Bool, message: String) { if cond() { print(message) } }   // 2

struct Grid {
    var cells: [Int] = []
    init(rows: Int, cols: Int, fill: Int) { cells = Array(repeating: fill, count: rows * cols) }   // 3: an initializer
    subscript(row: Int, col: Int) -> Int { return cells[row + col] }                               // 2: a subscript
    func methodFour(a: Int, b: Int, c: Int, d: Int) -> Int { return a + b + c + d }                // 4: a method
    static func + (lhs: Grid, rhs: Grid) -> Grid { return lhs }                                    // 2: an operator
}

// a nested func: each def counts its own direct children only (the outer's 1, never its body's nested 2)
func nestedOuterOne(_ a: Int) -> Int {                                                           // 1: not 3
    func nestedInnerTwo(_ x: Int, _ y: Int) -> Int { return x + y }                                // 2: its own
    return nestedInnerTwo(a, a)
}

protocol Shape {
    func scaled(by factor: Double, around origin: Double) -> Double                                  // 2: a protocol requirement
}

// negatives: these read the same before and after the fix
func noneZero() -> Int { return 0 }                                                               // 0
func bodyClosureZero() -> Int { let g = { (x: Int, y: Int, z: Int) in x + y + z }; return g(1, 2, 3) }   // 0: the closure's 3 are its own
func trailingZero() -> [Int] { return [3, 1, 2].sorted { a, b in a < b } }                        // 0: a trailing closure's are its own

final class Holder {
    var count = 0
    deinit { count = 0 }
}

func caller() -> Int {
    var n = 1
    inoutTwo(&n, by: 2)
    let g = Grid(rows: 1, cols: 1, fill: 0)
    return labelsTwo(from: 1, 2) + variadicOne(1, 2, 3) + defaultedThree(a: 1) + fnTypeOne { $0 + $1 }
        + g.methodFour(a: 1, b: 2, c: 3, d: 4) + g[0, 0] + noneZero() + bodyClosureZero() + trailingZero().count + n
}

// arm D: statement-level calls whose argument count differs from params= (3 against 1, 1 against 3). They bind while
// Swift's arityExact and paramsMin stay 0; either one turning on drops the edge.
func argcCaller() -> Int {
    let v = variadicOne(1, 2, 3)
    let w = defaultedThree(a: 1)
    return v + w
}
