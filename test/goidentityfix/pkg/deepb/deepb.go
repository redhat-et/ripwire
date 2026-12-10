package deepb

// the namesakes: another package's Base (with a Ping of its own) and Hub (whose embedded Leaf has a Pong)
type Base struct{}

func (b *Base) Ping() int { return 10 }

func (b *Base) Hello() int { return 20 }

type Other struct {
	Base
}

type Hub struct {
	Leaf
}

type Leaf struct{}

func (l *Leaf) Pong() int { return 40 }
