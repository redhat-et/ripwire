public struct Dims {
  public subscript(g: Swift.Int) -> Swift.Int {
    get
  }
}
extension Dims : Swift.Equatable {
  public static func == (lhs: Dims, rhs: Dims) -> Swift.Bool
}
@frozen public struct Fixed {
  @inlinable public init(h: Swift.Bool = true) {
  }
}
public protocol Sizing {}
extension Fixed : Sizing {}
