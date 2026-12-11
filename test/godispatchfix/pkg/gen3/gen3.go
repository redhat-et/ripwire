package gen3

type Fetcher[T any] interface {
	Fetch() T
}

type IntBox struct{ v int }

func (b IntBox) Fetch() int { return b.v }

// GenBox[int] is a Fetcher[int], GenBox[string] is not: whether GenBox's own T may be int (its constraint, its other methods)
// is not read, so the call keeps the name tiers.
type GenBox[T any] struct{ v T }

func (b GenBox[T]) Fetch() T { return b.v }

func UseFetch(g Fetcher[int]) int {
	return g.Fetch()
}
