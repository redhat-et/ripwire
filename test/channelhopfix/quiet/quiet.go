package quiet

type Quiet struct {
	closed chan int
	sent   chan int
	byName map[string]chan int
	list   []int
	loop   chan int
}

func (q *Quiet) CloseOnly() { close(q.closed) }

func (q *Quiet) SendOnly(n int) { q.sent <- n }

// a map of channels is no channel field
func (q *Quiet) MapSend(n int) { q.byName["a"] <- n }

func (q *Quiet) MapReceive() int { return <-q.byName["a"] }

// ranging over a slice field is no receive
func (q *Quiet) SliceRange() {
	for i := range q.list {
		_ = i
	}
}

// Echo reads the channel and puts back onto it: no way in to itself
func (q *Quiet) Echo() {
	v := <-q.loop
	q.loop <- v
}

// a local and a parameter channel are not struct fields
func LocalSend() {
	jobs := make(chan int, 1)
	jobs <- 1
	paramReceive(jobs)
}

func paramReceive(jobs chan int) int { return <-jobs }
