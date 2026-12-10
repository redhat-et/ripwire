package sealcall

// I's seal is sealcall.seal; Reseal calls it through the interface.
type I interface {
	Run()
	seal()
}

type Real struct{}

func (Real) Run()  {}
func (Real) seal() {}

func Reseal(i I) {
	i.seal()
}
