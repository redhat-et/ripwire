protocol Pair {}
protocol Other {}
protocol Boxed {}
struct Multi {}
extension Multi: Pair, Other {}
struct Holder {
    struct Inner {}
}
extension Holder.Inner: Pair {}
struct Generic<T> {}
extension Generic: Pair where T: Other {}
extension Multi: Mod.Boxed {}
struct Attributed {}
extension Attributed: @unchecked Pair {}
