package app

import (
	"strings"

	u "github.com/rivo/uniseg"

	"example.com/u/util"
)

func StdJoin(p []string) string { return strings.Join(p, ",") } // the standard library's Join: no use of util.Join

func Aliased(s string) int { return u.StringWidth(s) } // the dependency through a renamed import: no use of util.StringWidth

func TreeJoin(a, b string) string { return util.Join(a, b) } // the in-tree package: a use
