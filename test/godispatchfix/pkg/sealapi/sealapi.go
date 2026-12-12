package sealapi

// seal is unexported: only a method declared in THIS package can satisfy it (CR #1023 on train-072b).
type I interface {
	Run()
	seal()
}

type Real struct{}

func (Real) Run()  {}
func (Real) seal() {}
