package sealembed

// I's seal() and J's seal() are one method name: both are declared in this package (CR #1030).
type I interface {
	Run()
	seal()
}

type J interface {
	seal()
}

// W gets seal() promoted from the embedded J and declares Run(): W implements I.
type W struct{ J }

func (W) Run() {}

func UseSealed(i I) {
	i.Run()
}
