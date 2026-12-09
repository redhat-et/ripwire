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

// StringBox's Get returns a string: a Getter[string], never a Getter[int] (CR #1023 on train-072b: a type parameter was proof).
type StringBox struct{ s string }

func (b StringBox) Get() string { return b.s }

// A generic caller writes no type argument the reader can substitute: the call keeps the name tiers.
func UseGetT[T any](g Getter[T]) T {
	return g.Get()
}

// Pair has two members over T: a type implements Pair[int] only when BOTH match after substitution.
type Pair[T any] interface {
	First() T
	Put(v T)
}

type Full struct{ v int }

func (f Full) First() int { return f.v }
func (f Full) Put(v int)  { f.v = v }

// Half's First fits Pair[int], its Put takes a string: not a Pair[int].
type Half struct{ v int }

func (h Half) First() int  { return h.v }
func (h Half) Put(s string) { _ = s }

func UsePair(p Pair[int]) int {
	return p.First()
}
