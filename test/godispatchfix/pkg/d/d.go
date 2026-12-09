package d

// Wrong has both of iface.Scorer's names, but Score takes an argument: it does NOT implement iface.Scorer.
type Wrong struct{}

func (w *Wrong) Score(x int) int { return x }

func (w *Wrong) Name() string { return "wrong" }

// Half has Score() but Name takes an argument: it does NOT implement iface.Scorer either.
type Half struct{}

func (h *Half) Score() int { return 3 }

func (h *Half) Name(x int) string { return "half" }

// Good implements iface.Scorer through a promoted Name (the embedded struct Base's) and its own Score.
type Base struct{}

func (b *Base) Name() string { return "base" }

type Good struct {
	Base
}

func (g *Good) Score() int { return 4 }
