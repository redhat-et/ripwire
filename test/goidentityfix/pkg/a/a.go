package a

// Scorer shares the interface's name but lacks Name(): it does NOT implement iface.Scorer.
type Scorer struct{}

func (s *Scorer) Score() int { return 1 }
