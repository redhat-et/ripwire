package sig2

import (
	ctxpkg "context"

	mm "example.com/m/pkg/meta"
	"example.com/m/pkg/sig"
)

// Meta is a namesake of meta.Meta in another package: a different type.
type Meta struct{}

// Safe implements sig.Queue: an import alias (mm, ctxpkg), []uint8 for []byte, named results, sig.Pred for Pred.
type Safe struct{}

func (s *Safe) Add(item string)                         {}
func (s *Safe) Put(b []uint8)                           {}
func (s *Safe) Log(xs ...string)                        {}
func (s *Safe) Upsert(x *mm.Meta)                       {}
func (s *Safe) Run(c ctxpkg.Context) (n int, err error) { return 0, nil }
func (s *Safe) Filter(p sig.Pred) int                   { return 0 }

// ErrQ's Add returns an error: not a sig.Queue.
type ErrQ struct{}

func (e *ErrQ) Add(item string) error             { return nil }
func (e *ErrQ) Put(b []byte)                      {}
func (e *ErrQ) Log(xs ...string)                  {}
func (e *ErrQ) Upsert(x *mm.Meta)                 {}
func (e *ErrQ) Run(c ctxpkg.Context) (int, error) { return 0, nil }
func (e *ErrQ) Filter(p sig.Pred) int             { return 0 }

// IntQ's Add takes an int: not a sig.Queue.
type IntQ struct{}

func (q *IntQ) Add(item int)                      {}
func (q *IntQ) Put(b []byte)                      {}
func (q *IntQ) Log(xs ...string)                  {}
func (q *IntQ) Upsert(x *mm.Meta)                 {}
func (q *IntQ) Run(c ctxpkg.Context) (int, error) { return 0, nil }
func (q *IntQ) Filter(p sig.Pred) int             { return 0 }

// SliceQ's Log takes a slice, not a variadic: not a sig.Queue.
type SliceQ struct{}

func (q *SliceQ) Add(item string)                   {}
func (q *SliceQ) Put(b []byte)                      {}
func (q *SliceQ) Log(xs []string)                   {}
func (q *SliceQ) Upsert(x *mm.Meta)                 {}
func (q *SliceQ) Run(c ctxpkg.Context) (int, error) { return 0, nil }
func (q *SliceQ) Filter(p sig.Pred) int             { return 0 }

// OtherQ's Upsert takes *meta.Other: not a sig.Queue.
type OtherQ struct{}

func (q *OtherQ) Add(item string)                   {}
func (q *OtherQ) Put(b []byte)                      {}
func (q *OtherQ) Log(xs ...string)                  {}
func (q *OtherQ) Upsert(x *mm.Other)                {}
func (q *OtherQ) Run(c ctxpkg.Context) (int, error) { return 0, nil }
func (q *OtherQ) Filter(p sig.Pred) int             { return 0 }

// LocalQ's Upsert takes this package's namesake Meta: not a sig.Queue.
type LocalQ struct{}

func (q *LocalQ) Add(item string)                   {}
func (q *LocalQ) Put(b []byte)                      {}
func (q *LocalQ) Log(xs ...string)                  {}
func (q *LocalQ) Upsert(x *Meta)                    {}
func (q *LocalQ) Run(c ctxpkg.Context) (int, error) { return 0, nil }
func (q *LocalQ) Filter(p sig.Pred) int             { return 0 }

// FuncQ's Filter takes an unnamed func type, not sig.Pred: not a sig.Queue.
type FuncQ struct{}

func (q *FuncQ) Add(item string)                     {}
func (q *FuncQ) Put(b []byte)                        {}
func (q *FuncQ) Log(xs ...string)                    {}
func (q *FuncQ) Upsert(x *mm.Meta)                   {}
func (q *FuncQ) Run(c ctxpkg.Context) (int, error)   { return 0, nil }
func (q *FuncQ) Filter(p func(item string) bool) int { return 0 }
