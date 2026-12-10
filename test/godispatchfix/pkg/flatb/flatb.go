package flatb

// K's seal is flatb.seal: another method than flata.seal.
type K interface {
	seal()
}

type FlatY struct{}

func (FlatY) seal() {}
