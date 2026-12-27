protocol Faraway {}
extension Twin: Faraway {}
struct Left { struct Item {} }
struct Right { struct Item {} }
extension Right.Item: Faraway {}
extension Lone: Faraway {}
