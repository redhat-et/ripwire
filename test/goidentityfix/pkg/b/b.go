package b

type Plugin struct{}

func (p *Plugin) Score() int { return 2 }

func (p *Plugin) Name() string { return "b" }
