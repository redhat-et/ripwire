package app

import (
	"strings"

	"example.com/u/util"
)

// A local binding named like the imported package makes `strings.Fields( s )` a call on that VALUE, not on the package.

func ParamShadow(strings util.Splitter, s string) []string { return strings.Fields(s) } // in-tree type: the receiver narrows

func IfaceShadow(strings interface{ Fields(string) []string }, s string) []string { return strings.Fields(s) } // may be util.Splitter

func LocalShadow(s string) []string {
	strings := util.Splitter{Sep: ","}
	return strings.Fields(s)
}

func RangeShadow(xs []util.Splitter, s string) int {
	n := 0
	for _, strings := range xs {
		n += len(strings.Fields(s)) // the range variable is a util.Splitter
	}
	return n
}

func StdFields(s string) []string { return strings.Fields(s) } // no shadow: the standard library's Fields, no use

func LaterShadow(s string, xs []util.Splitter) int {
	n := len(strings.Fields(s)) // before the range variable exists: the standard library's Fields, no use
	for _, strings := range xs {
		n += len(strings.Fields(s)) // inside the loop: the range variable's
	}
	return n
}
