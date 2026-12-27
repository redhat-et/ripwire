protocol Outside {}
struct Plain {}
extension String: Outside {}
extension Array: Outside where Element: Outside {}
extension Plain where T: Outside {}
extension Plain {}
extension Plain { func f(x: Outside) {} }
extension [Int]: Outside {}
extension Plain: ~Outside {}
