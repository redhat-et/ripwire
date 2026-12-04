fun sw(x: Int): Int {
    var r = 0
    when (x) {
        1 -> r = 10
        2 -> r = 20
        3 -> r = 30
        else -> r = 0
    }
    return r
}

fun bo(a: Boolean, b: Boolean, c: Boolean): Int {
    if (a && b || c) { return 1 }
    return 0
}

fun nl(xs: List<Int>, ys: List<Int>): Int {
    var n = 0
    for (i in xs) {
        for (j in ys) {
            if (i == j) { n += 1 }
        }
    }
    return n
}

fun t2(f: () -> Unit, g: () -> Unit) {
    try { f() } catch (e: IllegalStateException) { g() } catch (e: Exception) { g() }
}

fun nc(a: Int?, b: Int): Int {
    return a ?: b
}

fun tc(f: () -> Unit, g: () -> Unit) {
    try { f() } catch (e: Exception) { g() }
}
