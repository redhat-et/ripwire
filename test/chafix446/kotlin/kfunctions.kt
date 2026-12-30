package demo

open class KFunctionBase
interface KFunctionResult
class KFunctionValue : KFunctionResult

class KCallable : KFunctionBase(), (Int) -> KFunctionResult {
    override fun invoke(value: Int): KFunctionResult = KFunctionValue()
}

class KUnitCallable : () -> Unit {
    override fun invoke() {}
}
