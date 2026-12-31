package gaps

import "example.com/channelhop/pool2"

type Base struct{ work chan int }

func NewBase() *Base { return &Base{work: make(chan int, 1)} }

func (b *Base) Drain() int { return <-b.work }

// Known gaps, each a real hand-off to Drain that prints no hop today.

// Derived embeds Base, so d.work is Base.work
type Derived struct{ Base }

func (d *Derived) FeedEmbedded(n int) { d.work <- n }

// the type of b is a call's result
func FeedCallResult(n int) {
	b := NewBase()
	b.work <- n
}

// the struct is reached through another field
type Owner struct{ base *Base }

func (o *Owner) FeedNested(n int) { o.base.work <- n }

// the struct belongs to another package
func FeedImported(s *pool2.Shared, n int) { s.Work <- n }
