package preany

// No `any` of this package's own: the predeclared one adds nothing, so a type with Go alone implements Goer.
type Goer interface {
	any
	Go()
}

type JustGo struct{}

func (JustGo) Go() {}

func Start(g Goer) {
	g.Go()
}
