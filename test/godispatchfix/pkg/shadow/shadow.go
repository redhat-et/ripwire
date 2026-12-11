package shadow

// This package declares its own `any`: an interface embedding it needs Name() too (CR #1023 on train-072b: the predeclared
// rule was applied before the written name was resolved).
type any interface {
	Name() string
}

type Runner interface {
	any
	Run()
}

type OnlyRun struct{}

func (OnlyRun) Run() {}

type Both struct{}

func (Both) Run()          {}
func (Both) Name() string { return "b" }

func Drive(r Runner) {
	r.Run()
}
