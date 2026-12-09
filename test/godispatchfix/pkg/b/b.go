package b

import "example.com/m/pkg/iface"

type Plugin struct{}

func (p *Plugin) Score() int { return 2 }

func (p *Plugin) Name() string { return "b" }

// Rescore is a Plugin method calling through the interface: the caller's own type is no likelier a target than another.
func (p *Plugin) Rescore(s iface.Scorer) int {
	return s.Score()
}
