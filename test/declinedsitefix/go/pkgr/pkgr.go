package pkgr

import (
	"fmt"
	"io"
)

// Info is what every packager reads.
type Info struct {
	Target string
}

// Packager is implemented once per package format. It embeds fmt.Stringer, an interface outside the tree, so its
// method set is OPEN: no implementor can be proven and a call through it stays declined (the closed twin is built
// by test/declinedsitecheck.sh with this embed removed, and its calls are proven dispatch edges).
type Packager interface {
	ConventionalFileName(info *Info) string
	Package(info *Info, w io.Writer) error
	fmt.Stringer
}

var registry = map[string]Packager{}

// Get looks a packager up by format name.
func Get(format string) (Packager, error) {
	return registry[format], nil
}

// WithDefaults fills the defaults in.
func WithDefaults(info *Info) *Info {
	return info
}
