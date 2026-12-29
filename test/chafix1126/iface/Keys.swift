public struct Box { public struct Inner {} }
public struct Crate { public struct Inner {} }
public protocol Keyed {}
public protocol Paired {}
@available(macOS 14.0, *)
extension Box.Inner : Paired {
  public typealias T = Swift.Int
  public init<D>(_ d: D, kem: Swift.Int) throws where D : Swift.Sequence
  public func render(kem: Swift.Int) throws -> Swift.String
}
@available(macOS 14.0, *)
extension Crate.Inner : Keyed {
  public init()
}
