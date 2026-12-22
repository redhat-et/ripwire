// GO-RECEIVER-PARAMS fixture (test/goreceiverparamscheck.sh): one row per Go method shape. The comment on each def is its
// expected params= value: the parameters a call passes, never the receiver.
package recv

type Box struct{ n int }

type Set[T comparable] struct{ m map[T]bool }

type Celsius float64

type Speaker interface {
	Speak(a int, b string) string // params 2: an interface method has no receiver list
}

func (b Box) ValueTwo(a int, c int) int { return b.n + a + c } // params 2: value receiver

func (b *Box) PointerTwo(a int, c string) int { return b.n + a + len(c) } // params 2: pointer receiver

func (s *Set[T]) GenericThree(v T, w T, n int) bool { return s.m[v] && s.m[w] && n > 0 } // params 3: generic receiver

func (Celsius) UnnamedZero() float64 { return 0 } // params 0: unnamed receiver

func (b Box) LiteralZero() int { // params 0: the func literal in the body is not the method's list
	f := func(x int, y int) int { return x + y }
	return f(b.n, 1)
}

type List[K comparable, V any] struct{ m map[K]V }

func (*Box) UnnamedPtrTwo(a int, c int) int { return a + c } // params 2: unnamed pointer receiver (*Box)

func (l *List[K, V]) PairFour(k K, v V, n int, m int) bool { return n+m > 0 } // params 4: two type parameters in the receiver

func PlainThree(a int, b int, c string) int { return a + b + len(c) } // params 3: a plain func

var Handler = func(x int, y string) int { return x + len(y) } // a func literal bound to a var: a var row, no params=
