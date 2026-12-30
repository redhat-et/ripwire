namespace Lib { public static class Outer { public static class Inner { public static int Make() => 1; } } }
namespace Lib { public class Parent { public static int Make() => 2; } public class Child : Parent { } }
namespace Other { public static class Inner { public static int Make() => 3; } }
namespace Other { public class Tool { public int Make() => 4; } }
