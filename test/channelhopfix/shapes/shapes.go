package shapes

type Hub struct {
	in   <-chan int
	out  chan<- int
	both chan int
	stop chan struct{}
}

// a select's send and receive cases count, and a receive that is bound, compared or dropped is one receive
func (h *Hub) SelectSend(n int) {
	select {
	case h.both <- n:
	default:
	}
}

func (h *Hub) SelectReceive() {
	select {
	case v, ok := <-h.both:
		if ok {
			sinkBoth(v)
		}
	case <-h.stop:
		sinkStop()
	}
}

func (h *Hub) Halt() { h.stop <- struct{}{} }

func sinkBoth(n int) {}

func sinkStop() {}

// the receiver of the field is a parameter, not the method's own
func Feed(h *Hub, n int) { (h.both) <- n }

// a goroutine's body belongs to the function that starts it
func (h *Hub) Spawn() {
	go func() {
		for range h.both {
			spawned()
		}
	}()
}

func spawned() {}

// a local built here, in the same function
func Pipe() {
	h := &Hub{both: make(chan int, 1)}
	h.both <- 1
}

// the inner h is another type, so its send is not on Hub.both
type Other struct{ both chan int }

func Shadow(h *Hub) {
	{
		h := Other{}
		h.both <- 1
	}
}

// a generic struct
type Box[T any] struct{ items chan T }

func (b *Box[T]) Put(v T) { b.items <- v }

func (b *Box[T]) Take() T { return <-b.items }
