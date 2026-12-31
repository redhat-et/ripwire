package pool2

type Shared struct{ Work chan int }

func (s *Shared) DrainShared() int { return <-s.Work }
