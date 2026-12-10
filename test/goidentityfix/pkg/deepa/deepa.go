package deepa

// CR #1023 (depth >= 2): Mid embeds THIS package's Base, which owns no Ping; its own embedded Deep does (depth 3).
// Package deepb declares another Base, which has a Ping of its own, and another Hub.
type Deep struct{}

func (d *Deep) Ping() int { return 1 }

type Base struct {
	Deep
}

func (b *Base) Hello() int { return 2 }

type Mid struct {
	Base
	Core
}

// Core is one package's type: a depth-2 promotion through it is proven before and after
type Core struct{}

func (c *Core) Spin() int { return 3 }

// Hub is a name deepb shares: deepa.Hub embeds Spoke (no Pong), Spoke embeds Wheel (Pong, depth 3)
type Hub struct {
	Spoke
}

type Spoke struct {
	Wheel
}

type Wheel struct{}

func (w *Wheel) Pong() int { return 4 }
