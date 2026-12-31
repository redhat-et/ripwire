<?php
namespace Demo;
class Base {}
interface Bar {}
interface Baz {}
trait Shared {}
class A extends Base {}
class B extends Base implements Bar {}
class C extends \Demo\Base {}
class Pair implements Bar, /* second */ Baz {}
class Relative extends namespace\Base {}
abstract class Middle extends Base {}
final class Leaf extends Middle {}
interface Both extends Bar, Baz {}
class User { use Shared; }
$anonymous = new class extends Base {};
enum Choice implements Bar { case One; }
