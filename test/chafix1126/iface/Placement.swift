public struct Placement : Swift.Equatable {
  public static func == (a: Placement, b: Placement) -> Swift.Bool
  public struct Set : Swift.OptionSet {
    public init(rawValue: Swift.Int)
    public let rawValue: Swift.Int
  }
}
public protocol Settable {}
extension Swift.Set : Settable {}
