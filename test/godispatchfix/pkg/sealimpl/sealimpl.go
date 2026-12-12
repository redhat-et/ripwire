package sealimpl

// T's seal is sealimpl.seal, a different method name from sealapi.seal: T is no sealapi.I.
type T struct{}

func (T) Run()  {}
func (T) seal() {}
