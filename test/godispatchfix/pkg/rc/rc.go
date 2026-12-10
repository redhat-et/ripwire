package rc

import "example.com/m/pkg/iface"

// Reader is embedded in ReadCloser: the set is Read() and Close().
type Reader interface {
	Read() int
}

type ReadCloser interface {
	Reader
	// Close releases it.
	Close() int
}

// Named embeds an interface of another package: its set is iface.Scorer's Score and Name, and Tag.
type Named interface {
	iface.Scorer
	Tag() string
}

// File reads and closes: a ReadCloser.
type File struct{}

func (f *File) Read() int  { return 1 }
func (f *File) Close() int { return 0 }

// Pipe only closes: no ReadCloser (and no Reader).
type Pipe struct{}

func (p *Pipe) Close() int { return 0 }

// Labeled scores, names and tags: a Named.
type Labeled struct{}

func (l *Labeled) Score() int    { return 5 }
func (l *Labeled) Name() string  { return "l" }
func (l *Labeled) Tag() string   { return "t" }

func UseClose(r ReadCloser) int {
	return r.Close()
}

func UseTag(n Named) string {
	return n.Tag()
}
