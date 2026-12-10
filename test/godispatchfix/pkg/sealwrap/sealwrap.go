package sealwrap

import "example.com/m/pkg/sealcall"

// Wrapper is a sealcall.I through sealcall.Real (Run and sealcall.seal promoted). Its own seal is sealwrap.seal, another method:
// a call of sealcall.I's seal never reaches it (CR #1023 on train-072b).
type Wrapper struct {
	sealcall.Real
}

func (Wrapper) seal() {}
