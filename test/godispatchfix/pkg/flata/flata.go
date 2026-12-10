package flata

// J's seal is flata.seal.
type J interface {
	seal()
}

// FlatX holds flata.seal and Run, but not flatb.seal: no flatc.I (CR #1023 on train-072b: flattening kept one seal).
type FlatX struct{}

func (FlatX) Run()  {}
func (FlatX) seal() {}
