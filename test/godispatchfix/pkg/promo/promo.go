package promo

// Go's selector rule at each embedding depth (CR #1023 on train-072b): a direct method shadows a promoted one, and two
// promotions of one name at the same depth are ambiguous, so neither is in the method set.
type Namer interface {
	Step()
	Label() string
}

type Base struct{}

func (Base) Label() string { return "base" }

// Shadowed's own Label() int hides Base.Label() string: not a Namer.
type Shadowed struct {
	Base
}

func (Shadowed) Label() int { return 1 }
func (Shadowed) Step()      {}

type Other struct{}

func (Other) Label() string { return "other" }

// Ambiguous gets Label() from Base and from Other at depth 1: not a Namer.
type Ambiguous struct {
	Base
	Other
}

func (Ambiguous) Step() {}

// Promoted gets Label() string from Base alone at depth 1: a Namer (the control).
type Promoted struct {
	Base
}

func (Promoted) Step() {}

// Settled embeds both, but its own Label() string is at depth 0: a Namer (the control).
type Settled struct {
	Base
	Other
}

func (Settled) Step()          {}
func (Settled) Label() string { return "settled" }

func Advance(n Namer) {
	n.Step()
}
