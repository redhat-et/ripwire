package flatc

import (
	"example.com/m/pkg/flata"
	"example.com/m/pkg/flatb"
)

// I needs flata.seal AND flatb.seal (two methods with one spelling) and Run.
type I interface {
	flata.J
	flatb.K
	Run()
}

// FlatBoth gets flata.seal from flata.FlatX and flatb.seal from flatb.FlatY (different names: no ambiguity) and has its own Run: a flatc.I.
type FlatBoth struct {
	flata.FlatX
	flatb.FlatY
}

func (FlatBoth) Run() {}

func UseFlat(i I) {
	i.Run()
}
