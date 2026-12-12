package sig

import (
	"context"

	"example.com/m/pkg/meta"
)

// Pred is a named func type: no class, still one type.
type Pred func(item string) bool

// Queue's implementors must match Add's parameter and result TYPES, not just its parameter count.
type Queue interface {
	Add(item string)
	Put(b []byte)
	Log(xs ...string)
	Upsert(m *meta.Meta)
	Run(ctx context.Context) (int, error)
	Filter(p Pred) int
}

func UseAdd(q Queue) {
	q.Add("x")
}

func UseUpsert(q Queue) {
	q.Upsert(nil)
}
