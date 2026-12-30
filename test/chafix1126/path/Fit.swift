protocol Fits {}
protocol Modded {}
protocol Three {}
protocol Binned {}
protocol Ghost {}
extension Rack.Shelf: Fits {}
extension MyModule.Thing: Modded {}
extension Alpha.Beta.Gamma: Three {}
extension Rack.Bin: Binned {}
extension Bin: Binned {}
extension Thing.Shelf: Ghost {}
extension Modded: Ghost {}
