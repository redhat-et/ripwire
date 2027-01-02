package util

// StringWidth is the in-tree namesake of uniseg.StringWidth.
func StringWidth(s string) int { return len(s) }

func Pad(s string) int { return StringWidth(s) + 1 } // a bare same-package call: an in-tree use

// Join is the in-tree namesake of the standard library's strings.Join.
func Join(a, b string) string { return a + b }
