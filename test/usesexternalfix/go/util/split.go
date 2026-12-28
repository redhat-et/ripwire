package util

// Splitter is an in-tree type whose method shares its name with the standard library's strings.Fields.
type Splitter struct{ Sep string }

func (s Splitter) Fields(in string) []string { return []string{in} }
