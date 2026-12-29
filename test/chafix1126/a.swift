class Base {}
protocol Bar {}
class A: Base {}
class B: Base, Bar {}
struct S: Bar {}
class E {}
extension E: Bar {}
