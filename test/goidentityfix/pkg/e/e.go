package e

// Helper is embedded UNQUALIFIED (same package); package f declares another Helper, which alone has Extra.
type Helper struct{}

func (h *Helper) Assist() int { return 4 }

type Local struct {
	Helper
}

func UseLocal(l *Local) int {
	return l.Assist()
}

func UseExtra(l *Local) int {
	return l.Extra()
}
