package store

// The same struct and field name as package pool's.
type Pool struct{ jobs chan int }

func (p *Pool) StoreOnly() int { return <-p.jobs }
