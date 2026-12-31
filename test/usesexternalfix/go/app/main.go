package app

import (
	"github.com/rivo/uniseg"

	"example.com/u/util"
)

func External(s string) int { return uniseg.StringWidth(s) } // the dependency's StringWidth: no use of util.StringWidth

func Internal(s string) int { return util.StringWidth(s) } // the in-tree package: a use

func Both(s string) int { return uniseg.StringWidth(s) + util.StringWidth(s) } // one of each on one line
