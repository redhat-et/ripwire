package h

import (
	"example.com/m/pkg/f"
	f2 "example.com/m/pkg/f"
)

// Wrap embeds the OTHER package's Helper by its qualified name: pkg/e declares a Helper too
type Wrap struct {
	f.Helper
}

// the second spec names the same package: it adds no second edge
var _ = f2.Helper{}

func UseWrap(w Wrap) {
	w.Assist()
}
