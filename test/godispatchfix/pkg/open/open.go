package open

import "fmt"

// Printer embeds an interface outside the tree: its method set is not all in view, so no list is proven.
type Printer interface {
	fmt.Stringer
	Print() int
}

// Number is a type-set constraint, never a dispatch type.
type Number interface {
	~int | ~float64
}

type Doc struct{}

func (d *Doc) Print() int     { return 1 }
func (d *Doc) String() string { return "doc" }

type Img struct{}

func (i *Img) Print() int { return 2 }

func UsePrint(p Printer) int {
	return p.Print()
}
