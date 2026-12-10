package d

// Unique is the only in-tree type of its name: an embedded d.Unique still promotes Do as a proven edge.
type Unique struct{}

func (u *Unique) Do() int { return 3 }
