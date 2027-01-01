package twins

// Two structs with a field of the same name: a send on one is no hand-off to a reader of the other.
type Left struct{ jobs chan int }

type Right struct{ jobs chan int }

func (l *Left) FeedLeft(n int) { l.jobs <- n }

func (r *Right) DrainRight() int { return leftOver(<-r.jobs) }

func leftOver(n int) int { return n }
