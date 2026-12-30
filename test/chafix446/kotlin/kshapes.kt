package demo

open class KBase(val x: Int = 0)
interface KBar
open class KGenericBase<T>
class KArg

class KCalled : KBase()
class KBare : KBar
class KMultiple : KBase(1), KBar
class KQualified : demo.KBase()
class KGeneric : KGenericBase<KArg>()
class KDelegated(b: KBar) : KBar by b

class KHolder {
    companion object KFactory : KBase(), KBar {}
    class KNested : KBase()
}

class KCommented : KBase(),
    /* a comment between delegation specifiers */
    KBar

object KObject : KBase(), KBar {}
enum class KEnum : KBar { ONE }

class KUnnamed {
    companion object : KBar {}
}

fun makeAnonymous(): KBar = object : KBar {}
fun makeBase(): KBase = KBase()
