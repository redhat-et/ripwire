package pool

type Job struct{ ID int }

type Pool struct {
	jobs    chan Job
	results chan int
}

func New() *Pool {
	p := &Pool{jobs: make(chan Job, 8), results: make(chan int, 8)}
	go p.worker()
	return p
}

// Submit hands a job to the worker through the jobs channel.
func (p *Pool) Submit(j Job) {
	p.jobs <- j
}

func (p *Pool) worker() {
	for j := range p.jobs {
		process(j)
	}
}

func process(j Job) {
	audit(j)
}

func audit(j Job) {}

// Collect reads results through a second channel field.
func (p *Pool) Collect() int {
	return <-p.results
}

func (p *Pool) publish(n int) {
	p.results <- n
}
