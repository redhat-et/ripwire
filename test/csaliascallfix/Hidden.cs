using I = Lib.Outer.Inner;
class FieldUser { Other.Tool I = new Other.Tool(); int RunField() { return I.Make(); } }
class LocalUser { int RunLocal( Other.Tool I ) { return I.Make(); } }
namespace Shade { class I { public static int Make() => 5; } class ShadeUser { int RunShade() { return I.Make(); } } }
