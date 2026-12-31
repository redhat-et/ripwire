package pool

func Run() {
	p := New()
	p.Submit(Job{ID: 1})
}
