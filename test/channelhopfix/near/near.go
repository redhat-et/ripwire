package near

type Buf struct {
	in   chan int
	stop chan struct{}
}

func (b *Buf) take() int { return <-b.in }

func (b *Buf) put(n int) { b.in <- n }

func (b *Buf) putAll(ns []int) {
	for _, n := range ns {
		b.in <- n
	}
}

func (b *Buf) serve() {
	for {
		select {
		case <-b.stop:
			return
		default:
			b.take()
		}
	}
}

func (b *Buf) halt() { b.stop <- struct{}{} }
