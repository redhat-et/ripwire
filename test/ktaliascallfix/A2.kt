package a

fun outer(): Int {
    fun build() = 0
    return build()
}
