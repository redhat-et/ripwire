package gen2

// Valuer is generic; the cases below are CR #1030's.
type Valuer[T any] interface {
	Value() T
}

type IntBox struct{ v int }

func (b IntBox) Value() int { return b.v }

type StringBox struct{ s string }

func (b StringBox) Value() string { return b.s }

// SliceBox's Value returns []T: no T makes it a Valuer[int], so its own type parameter proves nothing.
type SliceBox[T any] struct{ v []T }

func (b SliceBox[T]) Value() []T { return b.v }

func UseValue(g Valuer[int]) int {
	return g.Value()
}

// The inner g is a Valuer[string]: the parameter's `int` is not the binding this call reads.
func UseShadow(g Valuer[int]) string {
	{
		var g Valuer[string] = StringBox{}
		return g.Value()
	}
}
