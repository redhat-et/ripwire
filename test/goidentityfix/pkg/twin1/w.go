package twin1

// twin1 and twin2 are one package's two copies: each declares Base and a Panel that embeds it
type Base struct{}

func (b *Base) Render() int { return 1 }

type Panel struct {
	Base
}

func (p *Panel) Promoted() int {
	return p.Render()
}
