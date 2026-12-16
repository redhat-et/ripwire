// params 2: a Kotlin extension function's receiver type (its grammar `receiver` field) is no parameter list (unchanged)
fun String.shout(a: Int, b: Int): String = this + a + b
// params 1: a FUNCTION-TYPE receiver `((Int, Int) -> Int)` holds its own (Int, Int) list; neither it nor the real list may be lost or doubled
fun ((Int, Int) -> Int).twice(a: Int): Int = this(a, a)
