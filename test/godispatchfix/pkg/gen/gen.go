package gen

// Getter is generic: its implementors are compared by name and arity alone.
type Getter[T any] interface {
	Get() T
}

type IntBox struct{ v int }

func (b IntBox) Get() int { return b.v }

// Keyed's Get takes a key: no Getter.
type Keyed struct{}

func (k Keyed) Get(key string) int { return len(key) }

func UseGet(g Getter[int]) int {
	return g.Get()
}
